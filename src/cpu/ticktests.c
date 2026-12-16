#include <errno.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
// #include <unistd.h>
// can't include unistd.h bc it defines brk(), and so does fake6502.c
extern int close(int fd);
extern ssize_t write(int fd, void const *buf, size_t count);

// #include "fake6502.h"
// #include "registers.h"



// extern uint8_t penaltyaddr;
// extern uint8_t opcode;
// extern uint8_t waiting;

#include "./fake6502.c"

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

// extern struct regs regs;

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

struct branch_test {
    uint16_t pc;
    uint8_t opcode;
    bool did_branch;
    bool crossed_page;
    struct mem_access ticks[8];
};

struct arith_test {
    uint16_t pc;
    uint8_t opcode;
    bool is_bcd;
    enum REGWIDTH m;
    enum REGWIDTH x;
};

struct instruction_test {
    bool valid; // false when this slot is empty
    uint16_t pc;
    uint8_t opcode;
    bool is65c816;
    bool e;
    enum REGWIDTH m;
    enum REGWIDTH x;
    bool penaltyaddr;
    bool dp_aligned; // TODO add tests for unaligned dp access
    int cycles;
    struct mem_access ticks[16]; // 16 is enough for anything, including 2 iterations of mvn/mvp (which should only be 14)
};

struct c02_test {
    union {
        struct {
            struct instruction_test normal;
            struct instruction_test penalty;
        };
        struct instruction_test ix[2];
    };
};

struct emulation_test {
    union {
        struct {
            struct instruction_test normal;
            struct instruction_test penalty;
        };
        struct instruction_test ix[2];
    };
};

struct native_test {
    union {
        struct {
            struct instruction_test normal[2][2]; // indexed by M, X
            struct instruction_test penalty[2][2];
        };
        struct instruction_test ix[2][2][2];
    };
};

struct c02_test c02_tests[256];
struct emulation_test emulation_tests[256];
struct native_test native_tests[256];

static uint64_t start_clockticks6502 = 0;

static inline uint64_t this_tick() { return clockticks6502 - start_clockticks6502; }

static struct regs start_regs = {};

static struct instruction_test current_test;

static void record_access(uint16_t address, enum ACCESS_TYPE acctype) {
	assert(this_tick() < 16);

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

uint8_t read6502(uint16_t address, uint8_t bank) {
	clockticks6502++;
	record_access(address, ACC_READ);
    return TESTPROG[address];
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

// TODO read these from .prg
__attribute__((unused)) static uint16_t lblSTART = 0x84e;
//  al 000B0F .test_8bit
__attribute__((unused)) static uint16_t lblTEST_8BIT = 0xb0f;
// al 001117 .test_c816_16bit
__attribute__((unused)) static uint16_t lblTEST_16BIT = 0x1117;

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
    char const *prgpath = "../../../apps/cycletest/build/cycletest.prg";
    int fd = open(prgpath, O_RDONLY);
    if (fd < 0) fail("Failed to open %s - %m", prgpath);
    struct stat st;
    if (fstat(fd, &st) < 0) fail("Failed to stat %s - %m", prgpath);
    if ((size_t)st.st_size > sizeof(TESTPROG) - 0x7ff) fail("Program is too big?");
    uint8_t *data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (data == MAP_FAILED) fail("Failed to mmap file - %m");
    close(fd);
    memcpy(TESTPROG+0x801, data+2, st.st_size-2); // skip load address
    munmap(data, st.st_size);

    dump_mem("mem.dump");
}

static void initialize_test(uint16_t test_proc, bool is65c816) {
    init_mem(test_proc);
	reset6502(is65c816);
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
    if (test->valid) {
        if (test->is65c816)
            logln("65816 E=%hhu M=%d X=%d", test->e, test->m, test->x);
        else
            logln("65C02");
        logln("PC=%04hX, OPCODE=%02hhX, PENALTY=%hhu, DP ALIGNED=%hhu, CYCLES=%d",
              test->pc, test->opcode, test->penaltyaddr, test->dp_aligned, test->cycles);
        print_ticks(test);
    }
    else logln("<INVALID>");
}

__attribute__((noreturn)) static void print_mismatch_and_exit(struct instruction_test *prev) {
    logln("Mismatched ticks for the same opcode and conditions:\n"
          "\t%s OPCODE=%02hhX%s PENALTY=%hhu\n"
          "\tPREV PC=%04hX, THIS PC=%04hX",
          current_test.is65c816 ? "65816" : "65C02",
          current_test.opcode,
          current_test.is65c816 ? (current_test.e ? " E=1" : " E=0") : "",
          current_test.penaltyaddr, prev->pc, current_test.pc);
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

static void run_test(uint16_t test_target, bool is65c816) {
    initialize_test(test_target, is65c816);
    while (regs.pc != ENDTEST_PC) {
        current_test = (struct instruction_test){
            .valid = true,
            .pc = regs.pc,
            .is65c816 = regs.is65c816,
            .e = regs.e,
            .m = regs.status & FLAG_MEMORY_WIDTH,
            .x = regs.status & FLAG_INDEX_WIDTH,
            .dp_aligned = (regs.dp & 0x00FF) == 0,
        };
        start_clockticks6502 = clockticks6502;
        start_regs = regs;

        if (regs.pc == 0xc35) logln("at the jmp: jmp ($%04hX)", *(uint16_t*)&TESTPROG[regs.pc+1]);

        step6502();
        current_test.penaltyaddr = penaltyaddr;
        current_test.opcode = opcode;
        if (current_test.cycles > (int64_t)this_tick()) {
            fail("ticks are bad and stuff");
        }
        current_test.cycles = (int)this_tick();
        // if (opcode == 0x08 /* bra */ ||
        //     ((opcode & 0xE0) | 0x10) == opcode /* all branches are xxx1_0000 */) {
        //     // don't bother branches
        //     continue;
        // }
        // else if (!regs.is65c816 && ((opcode & 0xF0) | 0x0F) == opcode /* bbr/bbs are all xF */) {
        //     continue;
        // }
        // else
        if (opcode == 0xCB /* wai */) {
            waiting = 0; // there's no interrupts
            continue;
        }
        if (current_test.is65c816) {
            if (current_test.e) {
                struct instruction_test *prev = &emulation_tests[opcode].ix[current_test.penaltyaddr];
                if (prev->valid && !has_same_cycle_layout(prev, &current_test)) {
                    print_mismatch_and_exit(prev);
                }
                if (!prev->valid) *prev = current_test;
            }
            else {
                struct instruction_test *prev = &native_tests[opcode].ix[current_test.penaltyaddr][current_test.m][current_test.x];
                if (prev->valid && !has_same_cycle_layout(prev, &current_test)) {
                    print_mismatch_and_exit(prev);
                }
                if (!prev->valid) *prev = current_test;
            }
        }
        else {
            struct instruction_test *prev = &c02_tests[opcode].ix[current_test.penaltyaddr];
            if (prev->valid && !has_same_cycle_layout(prev, &current_test)) {
                print_mismatch_and_exit(prev);
            }
            if (!prev->valid) *prev = current_test;
        }
        if (start_regs.pc == 0xc35) logln("jumped to %04hX", regs.pc);
        if (regs.pc < test_target || (regs.pc > ENDTEST_PC && regs.pc != 0xFF00)) {
            logln("Derailed? PC=%04hX, START PC=%04hX OPCODE=%02hhX", regs.pc, start_regs.pc, opcode);
            // dump_mem("derail.dmp");
            break;
        }
    }
}

int main() {
    // initialize_test(lblTEST_16BIT, true);
    // run_test();
    // initialize_test(lblTEST_8BIT, true);
    // run_test();
    // initialize_test(lblTEST_8BIT, false);
    run_test(lblTEST_8BIT, false);

    logln("normal:");
    print_instruction_test(&c02_tests[0x90].normal);
    logln("penalty:");
    print_instruction_test(&c02_tests[0x90].penalty);
}
