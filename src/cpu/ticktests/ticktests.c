#include <errno.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
// #include <unistd.h>
// can't include unistd.h bc it defines brk(), and so does fake6502.c
extern int close(int fd);
extern ssize_t write(int fd, void const *buf, size_t count);

#include "fake6502.c"

#include "../../disasm.h"

#define zalloc(SZ) calloc(1, SZ)
#define zalloc_obj(TYP) zalloc(sizeof(TYP))
#define zalloc_arr(N, TYP) calloc(N, sizeof(TYP))

#define countof(ARR) (sizeof(ARR) / sizeof(*(ARR)))

#define log(MSG, ARGS...)                       \
    do {                                        \
        fprintf(stderr, MSG, ##ARGS);           \
    } while (0)

#define logln(MSG, ARGS...) log(MSG "\n", ##ARGS)

#define fail(MSG, ARGS...)                                  \
    do {                                                    \
        logln("%s:%d: " MSG, __FILE__, __LINE__, ##ARGS);   \
        exit(1);                                            \
    } while (0)

#ifdef assert
#undef assert
#endif
#define assert(EXPR) \
    fail("Assertion failed: %s", #EXPR);

enum REGWIDTH {
    REG_16BIT = 0, // to match M/X bit in status
    REG_8BIT = 1,
};

enum ACCESS_TYPE {
    ACC_NONE = 0,
    ACC_READ,
    ACC_WRITE,
};

struct mem_access {
    enum ACCESS_TYPE acctype;
    uint32_t tick;
    uint32_t address;
    bool is_clobber;
};


enum PENALTYFLAGS {
    PF_NONE = 0,
    PF_INDEXPAGE = 1,
    PF_DPALIGN = 2,
    PF_BCD = 4,
};
#define ALL_PENALTYFLAGS (PF_NONE | PF_INDEXPAGE | PF_DPALIGN | PF_BCD)
#define PENALTYFLAGS_BOUND (ALL_PENALTYFLAGS + 1)

#define COMMON_TEST_ATTRS								\
    {													\
        char const *funcname;							\
        bool is65c816;									\
        bool e;											\
        enum REGWIDTH m;								\
        enum REGWIDTH x;								\
    }

struct common_test_attrs COMMON_TEST_ATTRS;

static inline char *attrs_str(struct common_test_attrs *attrs) {
    static char buf[256] = "";
    if (attrs->is65c816) {
        snprintf(buf, sizeof(buf), "65816 E=%d M=%d X=%d", attrs->e, attrs->m, attrs->x);
        return buf;
    }
    else return "65C02";
}

static inline void print_attrs(struct common_test_attrs *attrs) {
    if (attrs->is65c816) {
        logln("funcname=%s, is65c816=%d, E=%d, M=%d, X=%d", attrs->funcname, attrs->is65c816, attrs->e, attrs->m, attrs->x);
    }
}

#define HAS_COMMON_TEST_ATTRS(FIELD)				\
    union {											\
        struct COMMON_TEST_ATTRS;					\
        struct common_test_attrs FIELD;				\
    }

// TODO maybe just include a copy of regs?
struct instruction_test {
    bool valid; // false when this slot is empty
    uint16_t pc;
    uint8_t opcode;
    uint8_t status;
    HAS_COMMON_TEST_ATTRS(attrs);
    enum PENALTYFLAGS penalties;
    int cycles;
    struct mem_access ticks[16]; // 16 is enough for anything, including 2 iterations of mvn/mvp (which should only be 14)
};

struct addrmode_test {
    bool valid;
    HAS_COMMON_TEST_ATTRS(attrs);
    enum PENALTYFLAGS penalties;
    struct instruction_test results[256];
};

struct test_group {
    HAS_COMMON_TEST_ATTRS(attrs);
    bool (*opcode_filter)(uint8_t, bool is65c816);
    enum PENALTYFLAGS all_penalties;
    // tests indexed by intersections of PENALTYFLAGS. mostly empty but even in
    // 2026 I think I can afford to waste a few kilobytes
    struct addrmode_test tests[PENALTYFLAGS_BOUND];
};

struct c816_batch {
    char const *funcname;
    enum PENALTYFLAGS all_penalties;
    bool (*opcode_filter)(uint8_t, bool);
    struct test_group emulation;
    struct test_group native[4]; // indexed by MX as 2-bit number
};

static uint64_t start_clockticks6502 = 0;

static inline uint64_t this_tick() { return clockticks6502 - start_clockticks6502; }

static struct regs start_regs = {};

static struct instruction_test current_test;

static void record_access(uint16_t address, enum ACCESS_TYPE acctype) {
    // assert(this_tick() < 16);
    if (this_tick() >= 16) {
        fail("this_tick()=%lu, clockticks6502=%lu, start_clockticks6502=%lu", this_tick(), clockticks6502, start_clockticks6502);
    }

    bool is_clobber = current_test.cycles >= (int)this_tick();
    current_test.ticks[this_tick()-1] = (struct mem_access){
        .acctype = acctype,
        .tick = this_tick(),
        .address = (uint32_t)address,
        .is_clobber = is_clobber,
    };
    current_test.cycles = (int)this_tick();
}

static uint8_t TESTPROG[0x10000];

uint8_t real_read6502(uint16_t address, uint8_t bank, bool debugOn, int16_t x16Bank) {
    if (!debugOn) {
        clockticks6502++;
        record_access(address, ACC_READ);
    }
    return TESTPROG[address];
}

uint8_t read6502(uint16_t addr, uint8_t bank) {
    return real_read6502(addr, bank, false, 0);
}

void write6502(uint16_t address, uint8_t bank, uint8_t value) {
    clockticks6502++;
    TESTPROG[address] = value;
    record_access(address, ACC_WRITE);
}

void vp6502() { /* logln("Vector pull %04hX", regs.pc); */ }
void stop6502(uint16_t addr, uint8_t bank) { logln("HALTED!"); }
uint8_t memory_get_ram_bank() { return 0; }
uint8_t memory_get_rom_bank() { return 0; }

static uint16_t RESET_ADDR = 0xFEF0;
#define ENDTEST_PC (RESET_ADDR + 3)

__attribute__((unused))
static void dump_mem(char const *fname) {
    {
        int fd = open(fname, O_WRONLY | O_CREAT, 0644);
        if (fd < 0) fail("Failed to open dump file %s - %m", fname);
        size_t nwrt = 0;
        while (nwrt < sizeof(TESTPROG)) {
            ssize_t n = write(fd,TESTPROG+nwrt, sizeof(TESTPROG)-nwrt);
            if (n < 0) fail("failed to write to dump file %s - %m", fname);
            nwrt += n;
        }
        close(fd);
    }
}

struct filedata {
    uint8_t const *data;
    size_t size;
};

struct prg {
    struct filedata file;
    uint8_t const *prog_start;
    size_t prog_len;
    uint16_t load_addr;
};

struct filedata load_file(char const *path) {
    struct filedata file = {};
    int fd = open(path, O_RDONLY);
    if (fd < 0) fail("Failed to open %s - %m", path);
    struct stat st;
    if (fstat(fd, &st) < 0) fail("Failed to stat %s - %m", path);
    file.data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (file.data == MAP_FAILED) fail("Failed to mmap file - %m");
    file.size = st.st_size;
    close(fd);
    return file;
}

static struct prg ticktests_c816;
static struct filedata symfile;

static uint16_t lookup_sym(char const *sym);

static void init_mem(uint16_t test_target) {
    memset(TESTPROG, 0, sizeof(TESTPROG));

    // init address 0xFF00 to just 'rti' (0x40) and point all the interrupt vectors at it (except reset)
    TESTPROG[0xFF00] = 0x40; // rti

    // Reset will JSR directly to the test target
    TESTPROG[RESET_ADDR] = 0x20;
    TESTPROG[RESET_ADDR+1] = (uint8_t)test_target;
    TESTPROG[RESET_ADDR+2] = (uint8_t)(test_target >> 8);


    // Emulation Vectors
    *(uint16_t*)(TESTPROG+0xFFFE) = 0xFF00;   // IRQB/BRK
    *(uint16_t*)(TESTPROG+0xFFFC) = RESET_ADDR; // RESET
    *(uint16_t*)(TESTPROG+0xFFFA) = 0xFF00;   // NMIB
    *(uint16_t*)(TESTPROG+0xFFF8) = 0xFF00;   // ABORTB
    *(uint16_t*)(TESTPROG+0xFFF4) = 0xFF00;   // COP

    // Native Vectors
    *(uint16_t*)(TESTPROG+0xFFEE) = 0xFF00;   // IRQB
    *(uint16_t*)(TESTPROG+0xFFEA) = 0xFF00;   // NMIB
    *(uint16_t*)(TESTPROG+0xFFE8) = 0xFF00;   // ABORTB
    *(uint16_t*)(TESTPROG+0xFFE6) = 0xFF00;   // BRK
    *(uint16_t*)(TESTPROG+0xFFE4) = 0xFF00;   // COP

    // TODO pass path
    char const *prgpath = "./asm/build/ticktests.prg";
    if (ticktests_c816.prog_start == 0) {
        ticktests_c816.file = load_file(prgpath);
        if (ticktests_c816.file.size < 2) fail("prg is too small");
        ticktests_c816.load_addr = *(uint16_t*)ticktests_c816.file.data;
        ticktests_c816.prog_len = ticktests_c816.file.size-2;
        ticktests_c816.prog_start = ticktests_c816.file.data+2;
    }

    if (ticktests_c816.prog_len > sizeof(TESTPROG) - ticktests_c816.load_addr)
        fail("Program is too big?");
    memcpy(TESTPROG+ticktests_c816.load_addr, ticktests_c816.prog_start, ticktests_c816.prog_len);

    uint16_t pABS = lookup_sym("ABS");
    uint16_t pZPPTR = lookup_sym("ZPPTR");
    uint16_t pPEI_TARGET = lookup_sym("PEI_TARGET");
    uint16_t ppei_target = lookup_sym("pei_target");

    *(uint16_t*)(TESTPROG+pZPPTR) = pABS;
    *(uint16_t*)(TESTPROG+pZPPTR+4) = pABS;
    *(uint16_t*)(TESTPROG+pPEI_TARGET) = ppei_target;
    *(uint16_t*)(TESTPROG+pPEI_TARGET+4) = ppei_target;

    dump_mem("mem.dump");
}

static uint16_t lookup_sym(char const *sym) {
    // static struct { char *sym; size_t len; uint16_t addr; } cache[256] = {};
    if (symfile.size == 0) {
        symfile = load_file("./asm/build/ticktests.prg.sym");
    }
    size_t const symlen = strlen(sym);
    // size_t end_of_cache = 0;
    // for (size_t i = 0; i < countof(cache); i++, end_of_cache++) {
    //     if (cache[i].sym == NULL) break;
    //     if (symlen == cache[i].len && !strcmp(sym, cache[i].sym)) return cache[i].addr;
    // }
    char const *buf = (char const*)symfile.data;
    char const *const end = buf+symfile.size;
    size_t buflen = symfile.size;
    // symbols are on column 11 of every line
    buf += 11;
    buflen -= 11;
    while (buf < end) {
        char *match = memmem(buf, buflen, sym, symlen);
        if (!match) break;
        if (*(match-1) == '.' && (match+symlen == end || *(match+symlen) == '\n')) {
            char *nptr = match - 8;
            char *end;
            uint64_t addr = strtol(nptr, &end, 16);
            errno = 0;
            if (*end != ' ' || end - nptr != 6 || addr > (uint64_t)UINT16_MAX)
                fail("error parsing number: %.6s", nptr);

            // if (end_of_cache < countof(cache)) {
            //     cache[end_of_cache].sym = malloc(symlen+1);
            //     strcpy(cache[end_of_cache].sym, sym);
            //     cache[end_of_cache].len = symlen;
            //     cache[end_of_cache].addr = (uint16_t)addr;
            // }
            return (uint16_t)addr;
        }
        char const *nl = memchr(buf, '\n', buflen);
        if (!nl) break;
        buflen -= nl - buf;
        buflen -= 11;
        buf = nl + 11;
    }
    fail("symbol not found: `%s'", sym);
}

static void print_ticks(struct instruction_test *test) {
    for (int i = 0; i < test->cycles; i++) {
        struct mem_access acc = test->ticks[i];
        if (acc.acctype == ACC_READ)
            logln("\t%d: READ  %04X", i, acc.address);
        else if (acc.acctype == ACC_WRITE)
            logln("\t%d: WRITE %04X", i, acc.address);
        else
            logln("\t%d: IO", i);
    }
}

__attribute__((unused))
static void print_instruction_test(struct instruction_test *test) {
    static char line[16] = "";
    if (test->valid) {
        if (test->is65c816)
            logln("65816 E=%hhu M=%d X=%d", test->e, test->m, test->x);
        else
            logln("65C02");
        int32_t ea;
        disasm(test->pc, 0, TESTPROG, line, sizeof(line)-1, 0, test->status, &ea);
        logln("PC=%04hX OPCODE=%02hhX   %.*s\nPENALTY=%hhu, DP ALIGNED=%hhu, CYCLES=%d",
              test->pc, test->opcode, (int)sizeof(line), line,
              !!(test->penalties & PF_INDEXPAGE), !(test->penalties & PF_DPALIGN), test->cycles);
        print_ticks(test);
    }
    else logln("<INVALID>");
    logln("");
}

__attribute__((noreturn)) static void print_mismatch_and_exit(struct instruction_test *prev) {
    logln("Mismatched ticks for the same opcode and conditions:\n"
          "\t%s OPCODE=%02hhX%s PENALTY=%hhu\n"
          "\tPREV PC=%04hX, THIS PC=%04hX",
          current_test.is65c816 ? "65816" : "65C02",
          current_test.opcode,
          current_test.is65c816 ? (current_test.e ? " E=1" : " E=0") : "",
          !!(current_test.penalties & PF_INDEXPAGE), prev->pc, current_test.pc);
    logln("\nPREVIOUS TICKS:");
    print_ticks(prev);
    logln("\nCURRENT TICKS:");
    print_ticks(&current_test);
    exit(1);
}

static bool has_same_cycle_layout(struct instruction_test *lhs, struct instruction_test *rhs) {
    if (lhs->cycles != rhs->cycles) return false;
    for (int i = 0; i < lhs->cycles; i++) {
        if (lhs->ticks[i].acctype != rhs->ticks[i].acctype) return false;
    }
    return true;
}


static void step_test() {
    start_clockticks6502 = clockticks6502;
    start_regs = regs;

    step6502();
    if (penaltyaddr) current_test.penalties |= PF_INDEXPAGE;
    current_test.opcode = opcode;
    if (current_test.cycles > (int64_t)this_tick()) {
        fail("ticks are bad and stuff");
    }
    current_test.cycles = (int)this_tick();
    if (opcode == 0xCB /* wai */) {
        waiting = 0; // there's no interrupts
        return;
    }
}

static inline bool is_branch(uint8_t opcode, bool is65c816) {
    if (((opcode & 0xE0) | 0x10) == opcode || opcode == 0x80) return true;
    if (is65c816 && opcode == 0x82) return true;
    if (!is65c816 && ((opcode & 0xF0) | 0x0F) == opcode) return true;
    return false;
}

static inline bool is_jmp(uint8_t opcode, bool is65c816) {
    if (opcode == 0x4C || opcode == 0x6C || opcode == 0x7C) return true;
    if (is65c816 && (opcode == 0x5C || opcode == 0xDC)) return true;
    return false;
}

static inline bool is_jsr(uint8_t opcode, bool is65c816) {
    if (opcode == 0x20) return true;
    if (is65c816 && (opcode == 0xFC || opcode == 0x22)) return true;
    return false;
}

static inline bool is_jump_or_branch(uint8_t opcode, bool is65c816) {
    return is_branch(opcode, is65c816) || is_jmp(opcode, is65c816) || is_jsr(opcode, is65c816);
}

static void run_batch(struct addrmode_test *batch) {
    uint16_t testproc = lookup_sym(batch->funcname);
    init_mem(testproc);
    reset6502(batch->is65c816);
    if (batch->penalties & PF_INDEXPAGE) {
        regs.x = 4;
        regs.y = 4;
    }
    if (batch->penalties & PF_DPALIGN) {
        regs.dp = 4;
    }
    if (batch->penalties & PF_BCD) {
        regs.status |= FLAG_DECIMAL;
    }
    if (batch->is65c816) {
        // reset6502 defaults to E=1 M=1 X=1
        if (!batch->e) {
            regs.e = 0;
            uint8_t mx = ((uint8_t)batch->m << 5) | ((uint8_t)batch->x << 4);
            regs.status &= ~0x30;
            regs.status |= mx;
        }
    }
    clockticks6502 = 0;
    while (regs.pc != ENDTEST_PC) {
        if (clockticks6502 > 1000)
            fail("runaway test? ran more than 1000 cycles");
        current_test = (struct instruction_test){
            .valid = true,
            .pc = regs.pc,
            .funcname = batch->funcname,
            .is65c816 = regs.is65c816,
            .e = regs.e,
            .m = (regs.status & FLAG_MEMORY_WIDTH) != 0,
            .x = (regs.status & FLAG_INDEX_WIDTH) != 0,
            .status = regs.status,
            .penalties = (regs.dp & 0x00FF) && PF_DPALIGN,
        };
        step_test();

        if (batch->results[opcode].valid && !has_same_cycle_layout(&batch->results[opcode], &current_test)) {
            print_mismatch_and_exit(&batch->results[opcode]);
        }
        batch->results[opcode] = current_test;
    }
}

static void run_test_group(struct test_group *group) {
    for (int flags = 0; flags < PENALTYFLAGS_BOUND; flags++) {
        // skip mask with flags we don't care about
        if (flags & ~group->all_penalties) continue;
        struct addrmode_test *batch = &group->tests[flags];
        batch->valid = true;
        batch->attrs = group->attrs;
        batch->penalties = flags;
        run_batch(batch);
    }
}

static void init_c816_batch(struct c816_batch *batch, char const *funcname,
                            enum PENALTYFLAGS all_penalties,
                            bool (*opcode_filter)(uint8_t, bool))
{
    memset(batch, 0, sizeof(*batch));
    batch->funcname = funcname;
    batch->all_penalties = all_penalties;
    batch->opcode_filter = opcode_filter;
    batch->emulation = (struct test_group){
        .funcname = funcname,
        .is65c816 = true,
        .e = true,
        .m = 1,
        .x = 1,
        .all_penalties = all_penalties,
        .opcode_filter = opcode_filter,
    };
    for (uint8_t mx = 0; mx < 4; mx++) {
        batch->native[mx] = (struct test_group){
            .funcname = funcname,
            .is65c816 = true,
            .e = false,
            .m = mx >> 1,
            .x = mx & 1,
            .all_penalties = all_penalties,
            .opcode_filter = opcode_filter,
        };
    }
}

static void validate_test_group(struct test_group *group) {
    for (int flags = 0; flags < PENALTYFLAGS_BOUND; flags++) {
        struct addrmode_test *batch = &group->tests[flags];
        if (flags & ~group->all_penalties) {
            if (batch->valid) {
                fail("INTERNAL ERROR: flags run which should not have been: func=%s, flags=%04b, all_penalties=%04b", group->funcname, flags, group->all_penalties);
            }
            continue;
        }
        if (!batch->valid) {
            fail("INTERNAL ERROR: flags which should have been run wree not: func=%s, flags=%04b, all_penalties=%04b", group->funcname, flags, group->all_penalties);
        }

        for (int opcode = 0; opcode < 256; opcode++) {
            struct instruction_test *optest = &batch->results[opcode];
            if (!optest->valid) continue;
            if (!group->opcode_filter(opcode, group->is65c816))
                optest->valid = false;
            else if ((batch->penalties & PF_BCD) && optable[opcode] != adc && optable[opcode] != sbc)
                optest->valid = false;
            else if (memcmp(&group->attrs, &optest->attrs, sizeof(group->attrs))) {
                logln("instruction test's attributes do not match its group's");
                log("group attrs:\n\t");
                print_attrs(&group->attrs);
                log("optest attrs:\n\t");
                print_attrs(&optest->attrs);

                print_instruction_test(optest);

                exit(1);
            }
        }
    }
}

static void validate_c816_batch(struct c816_batch *batch) {
    validate_test_group(&batch->emulation);
    for (uint8_t mx = 0; mx < 4; mx++) {
        validate_test_group(&batch->native[mx]);
    }
}

static void run_c816_batch(struct c816_batch *batch) {
    run_test_group(&batch->emulation);
    for (uint8_t mx = 0; mx < 4; mx++) {
        run_test_group(&batch->native[mx]);
    }
}

static int find_differences(struct addrmode_test *batch, int comparator_opcode, uint8_t *opcodes, int num_opcodes) {
    int num_differences = 0;
    struct instruction_test *comparator = &batch->results[comparator_opcode];
    for (int i = 0; i < num_opcodes; i++) {
        uint8_t opcode = opcodes[i];
        struct instruction_test *t = &batch->results[opcode];
        if (!has_same_cycle_layout(comparator, t)) {
            opcodes[num_differences++] = opcode;
        }
    }
    return num_differences;
}

static void print_batch(struct addrmode_test *batch) {
    int test_count = 0;
    uint8_t used_opcodes[256] = {};
    for (int opcode = 0; opcode < 256; opcode++) {
        struct instruction_test *t = &batch->results[opcode];
        if (!t->valid) continue;
        used_opcodes[test_count++] = opcode;
    }
    if (test_count == 0) {
        log("ERROR: no tests were run for batch %s ", batch->funcname);
        print_attrs(&batch->attrs);
        exit(1);
    }
    int nbatches = 1;
    int opcodes_left = test_count - 1;
    for (;;) {
        int diffs = find_differences(batch, used_opcodes[nbatches-1], used_opcodes+nbatches, opcodes_left);
        if (diffs == 0) break;
        opcodes_left = diffs;
        nbatches++;
    }

    logln("%s %s PIX=%d PDP=%d PBCD=%d has %d cycle layout%s:",
          batch->funcname, attrs_str(&batch->attrs),
          (batch->penalties & PF_INDEXPAGE) != 0,
          (batch->penalties & PF_DPALIGN) != 0,
          (batch->penalties & PF_BCD) != 0,
          nbatches, nbatches == 1 ? "" : "s");
    for (int i = 0; i < nbatches; i++) {
        struct instruction_test *t = &batch->results[used_opcodes[i]];
        char line[16] = "";
        int32_t ea;
        disasm(t->pc, 0, TESTPROG, line, sizeof(line)-1, 0, t->status, &ea);
        logln("\t%s", line);
        for (int i = 0; i < t->cycles; i++) {
            struct mem_access acc = t->ticks[i];
            if (acc.acctype == ACC_NONE)
                logln("\t%d: IO", i);
            else {
                int addrdiff = acc.address - t->pc;
                char addr[16] = "";
                if (addrdiff >= 0 && addrdiff < 5)
                    snprintf(addr, sizeof(addr), "PC+%d", addrdiff);
                else
                    snprintf(addr, sizeof(addr), "%04X", acc.address);

                if (acc.acctype == ACC_READ)
                    logln("\t%d: READ  %s", i, addr);
                else
                    logln("\t%d: WRITE %s", i, addr);
            }
        }
        logln("");
    }
}

static void print_group(struct test_group *group) {
    for (int flags = 0; flags < PENALTYFLAGS_BOUND; flags++) {
        struct addrmode_test *batch = &group->tests[flags];
        if (batch->valid) print_batch(batch);
    }
}

__attribute__((unused))
static bool abso_no_jmp(uint8_t opcode, bool is65c816) {
    return addrtable[opcode] == abso && !is_jump_or_branch(opcode, is65c816);
}

static int test_absolute() {
    char const *funcname = "absolute";
    struct c816_batch batch;
    init_c816_batch(&batch, funcname, PF_NONE | PF_BCD, abso_no_jmp);
    run_c816_batch(&batch);
    validate_c816_batch(&batch);

    print_group(&batch.emulation);
    for (uint8_t mx = 0; mx < 4; mx++) {
        print_group(&batch.native[mx]);
    }

    return 69420;
}

// static int test_absolute_x() {
//  bool is65c816 = true;
//  run_batch("absolute_x", is65c816, NULL);
//  int num_tests = 0;
//  for (int i = 0; i < 256; i++) {
//      if (current_run[i].valid && addrtable[i] == absx) {
//          num_tests++;
//          print_instruction_test(&current_run[i]);
//      }
//  }

//  run_batch("absolute_x", is65c816, x_across_page);
//  for (int i = 0; i < 256; i++) {
//      if (current_run[i].valid && addrtable[i] == absx) {
//          num_tests++;
//          print_instruction_test(&current_run[i]);
//      }
//  }

//  return num_tests;
// }

int main() {
    int num_tests = 0;
    num_tests += test_absolute();
    // num_tests += test_absolute_x();
    logln("%d instructions tested", num_tests);
    return 0;
}
