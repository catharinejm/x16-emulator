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

// TODO maybe just include a copy of regs?
struct instruction_test {
    bool valid; // false when this slot is empty
    uint16_t pc;
    uint8_t opcode;
    bool is65c816;
    bool e;
    enum REGWIDTH m;
    enum REGWIDTH x;
	uint8_t status;
    bool penaltyaddr;
    bool dp_aligned; // TODO add tests for unaligned dp access
    int cycles;
    struct mem_access ticks[16]; // 16 is enough for anything, including 2 iterations of mvn/mvp (which should only be 14)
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
    dump_mem("mem.dump");
}

static uint16_t lookup_sym(char const *sym) {
	if (symfile.size == 0) {
		symfile = load_file("./asm/build/ticktests.prg.sym");
	}
	size_t const symlen = strlen(sym);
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
			  test->penaltyaddr, test->dp_aligned, test->cycles);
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

static void run_test(struct instruction_test results[256]) {
    while (regs.pc != ENDTEST_PC) {
        current_test = (struct instruction_test){
            .valid = true,
            .pc = regs.pc,
            .is65c816 = regs.is65c816,
            .e = regs.e,
            .m = (regs.status & FLAG_MEMORY_WIDTH) != 0,
            .x = (regs.status & FLAG_INDEX_WIDTH) != 0,
			.status = regs.status,
            .dp_aligned = (regs.dp & 0x00FF) == 0,
        };
        start_clockticks6502 = clockticks6502;
        start_regs = regs;

        step6502();
        current_test.penaltyaddr = penaltyaddr;
        current_test.opcode = opcode;
        if (current_test.cycles > (int64_t)this_tick()) {
            fail("ticks are bad and stuff");
        }
        current_test.cycles = (int)this_tick();
        if (opcode == 0xCB /* wai */) {
            waiting = 0; // there's no interrupts
            continue;
        }

		if (results[opcode].valid && !has_same_cycle_layout(&results[opcode], &current_test)) {
			print_mismatch_and_exit(&results[opcode]);
		}
		results[opcode] = current_test;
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

int test_absolute() {
	struct instruction_test results[256] = {};
	// TODO read sym file
    // al 0008DF .absolute
	uint16_t absolute_tests = lookup_sym("absolute");
	bool is65c816 = true;
    initialize_test(absolute_tests, is65c816);
    run_test(results);
	int num_tests = 0;
	for (int i = 0; i < 256; i++) {
		if (results[i].valid && addrtable[i] == abso && !is_jsr(i, is65c816)) {
			num_tests++;
			print_instruction_test(&results[i]);
		}
	}
	return num_tests;
}

int test_absolute_x() {
	struct instruction_test results[256] = {};
	// TODO read sym file
	// al 00098E .absolute_x
	uint16_t absolute_x_tests = lookup_sym("absolute_x");
    initialize_test(absolute_x_tests, true /*65816*/);
    run_test(results);
	int num_tests = 0;
	for (int i = 0; i < 256; i++) {
		if (results[i].valid && addrtable[i] == absx) {
			num_tests++;
			print_instruction_test(&results[i]);
		}
	}

    initialize_test(absolute_x_tests, true /*65816*/);
	regs.x = 4; // page offset
	memset(results, 0, sizeof(results));
    run_test(results);
	for (int i = 0; i < 256; i++) {
		if (results[i].valid && addrtable[i] == absx) {
			num_tests++;
			print_instruction_test(&results[i]);
		}
	}

	return num_tests;
}

int main() {
	int num_tests = 0;
	num_tests += test_absolute();
	num_tests += test_absolute_x();
	logln("%d instructions tested", num_tests);
	return 0;
}
