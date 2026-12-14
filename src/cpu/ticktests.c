#include <string.h>
#include <assert.h>
#include <stdio.h>

#include "fake6502.h"
#include "registers.h"

extern struct regs regs;

enum REGWIDTH {
	REG_8BIT,
	REG_16BIT,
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

// 16 is enough ticks for any instruction other than mvn/mvp
static struct mem_access access_ticks[16] = {0};
static uint64_t start_clockticks6502 = 0;

static inline uint64_t this_tick() { return clockticks6502 - start_clockticks6502; }

static void record_access(uint16_t address, uint8_t bank, enum ACCESS_TYPE acctype) {
	assert(this_tick() < 16);
    bool is_clobber = access_ticks[this_tick()-1].acctype != ACC_NONE;
    access_ticks[this_tick()-1] = (struct mem_access){
		.acctype = acctype,
		.tick = this_tick(),
		.address = ((uint32_t)bank << 16) | (uint32_t)address,
		.is_clobber = is_clobber,
	};
}

// Really intended to hold zp, stack and a test instruction, based at address 0x0200
static uint8_t TESTPROG[1024];

uint8_t read6502(uint16_t address, uint8_t bank) {
	clockticks6502++;
	record_access(address, bank, ACC_READ);
	if (address == 0xFFFC) return 0x00;
	if (address == 0xFFFD) return 0x02; // test program is at 0x0200
	if (address < 1024) return TESTPROG[address];
	return 0x00;
}

void write6502(uint16_t address, uint8_t bank, uint8_t value) {
	clockticks6502++;
	record_access(address, bank, ACC_WRITE);
}

void vp6502() { printf("Vector pull?\n"); }
void stop6502() { printf("HALTED!\n"); }
uint8_t memory_get_ram_bank() { return 0; }
uint8_t memory_get_rom_bank() { return 0; }

void test_instruction(uint8_t *insn, size_t ilen, enum REGWIDTH mem_width, enum REGWIDTH index_width) {
	memset(TESTPROG, 0, sizeof(TESTPROG)); // I guess we could fill with NOP instead?
	memcpy(TESTPROG+0x200, insn, ilen);
	reset6502(true);
	// Emulation off
	regs.e = 0;
	// M and X are 8 bit by default
	if (mem_width == REG_16BIT)   regs.status &= ~0x20;
	if (index_width == REG_16BIT) regs.status &= ~0x10;
	memset(access_ticks, 0, sizeof(access_ticks));
    start_clockticks6502 = clockticks6502;
	step6502();
}

int main() {
	// asl $0400
	// uint8_t insn[] = {0x1e, 0x00, 0x04};
    uint8_t insn[] = { 0x22, 0x00, 0x04, 0x00 };
	test_instruction(insn, sizeof(insn), REG_16BIT, REG_16BIT);

	printf("instruction took %lu cycles\n", this_tick());
	printf("access ticks:\n");
	for (size_t n = 0; n < this_tick(); n++) {
		struct mem_access acc = access_ticks[n];
		printf("\t%zu: ", n+1);
		if (acc.acctype == ACC_NONE) printf("NONE");
		else if (acc.acctype == ACC_READ) printf("READ  %04X", acc.address);
		else printf("WRITE %04X", acc.address);
		if (acc.is_clobber) printf(" !!CLOBBER!!");
		printf("\n");
	}
}
