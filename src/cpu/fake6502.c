/* Fake6502 CPU emulator core v1.1 *******************
 * (c)2011 Mike Chambers (miker00lz@gmail.com)       *
 *****************************************************
 * v1.1 - Small bugfix in BIT opcode, but it was the *
 *        difference between a few games in my NES   *
 *        emulator working and being broken!         *
 *        I went through the rest carefully again    *
 *        after fixing it just to make sure I didn't *
 *        have any other typos! (Dec. 17, 2011)      *
 *                                                   *
 * v1.0 - First release (Nov. 24, 2011)              *
 *****************************************************
 * LICENSE: This source code is released into the    *
 * public domain, but if you use it please do give   *
 * credit. I put a lot of effort into writing this!  *
 *                                                   *
 *****************************************************
 * Fake6502 is a MOS Technology 6502 CPU emulation   *
 * engine in C. It was written as part of a Nintendo *
 * Entertainment System emulator I've been writing.  *
 *                                                   *
 * If you do discover an error in timing accuracy,   *
 * or operation in general please e-mail me at the   *
 * address above so that I can fix it. Thank you!    *
 *                                                   *
 *****************************************************
 * Usage:                                            *
 *                                                   *
 * Fake6502 requires you to provide two external     *
 * functions:                                        *
 *                                                   *
 * uint8_t read6502(uint16_t address, uint8_t bank)  *
 * void write6502(uint16_t address, uint8_t bank,    *
 * uint8_t value)                                    *
 *                                                   *
 * You may optionally pass Fake6502 the pointer to a *
 * function which you want to be called after every  *
 * emulated instruction. This function should be a   *
 * void with no parameters expected to be passed to  *
 * it.                                               *
 *                                                   *
 * This can be very useful. For example, in a NES    *
 * emulator, you check the number of clock ticks     *
 * that have passed so you can know when to handle   *
 * APU events.                                       *
 *                                                   *
 * To pass Fake6502 this pointer, use the            *
 * hookexternal(void *funcptr) function provided.    *
 *                                                   *
 * To disable the hook later, pass NULL to it.       *
 *****************************************************
 * Useful functions in this emulator:                *
 *                                                   *
 * void reset6502(bool c816)                         *
 *   - Call this once before you begin execution.    *
 *                                                   *
 * void exec6502(uint32_t tickcount)                 *
 *   - Execute 6502 code up to the next specified    *
 *     count of clock ticks.                         *
 *                                                   *
 * void step6502()                                   *
 *   - Execute a single instrution.                  *
 *                                                   *
 * void irq6502()                                    *
 *   - Trigger a hardware IRQ in the 6502 core.      *
 *                                                   *
 * void nmi6502()                                    *
 *   - Trigger an NMI in the 6502 core.              *
 *                                                   *
 * void hookexternal(void *funcptr)                  *
 *   - Pass a pointer to a void function taking no   *
 *     parameters. This will cause Fake6502 to call  *
 *     that function once after each emulated        *
 *     instruction.                                  *
 *                                                   *
 *****************************************************
 * Useful variables in this emulator:                *
 *                                                   *
 * uint64_t clockticks6502                           *
 *   - A running total of the emulated cycle count.  *
 *                                                   *
 * uint64_t instructions                             *
 *   - A running total of the total emulated         *
 *     instruction count. This is not related to     *
 *     clock cycle timing.                           *
 *                                                   *
 *****************************************************/

#include "registers.h"

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

// 6502 / 65816 registers

struct regs regs;

//helper variables
uint64_t instructions = 0; //keep track of total instructions executed
uint64_t clockticks6502 = 0, clockgoal6502 = 0;
uint16_t opcode_addr, oldpc, reladdr, value;
uint32_t ea;
uint32_t result;
uint8_t opcode, oldstatus;
uint64_t opticks;

bool warn_rockwell = true;

uint8_t penaltyop, penaltyaddr;
uint8_t penaltym = 0;
uint8_t penaltye = 0;
uint8_t penaltyn = 0;
uint8_t penaltyx = 0;
uint8_t penaltyd = 0;
uint8_t penaltyb = 0;
uint8_t penaltyio = 0;
uint8_t penaltybcd = 0;
uint8_t waiting = 0;

//externally supplied functions
extern uint8_t read6502(uint16_t address, uint8_t bank);
extern void write6502(uint16_t address, uint8_t bank, uint8_t value);
extern void stop6502(uint16_t address, uint8_t bank);
extern void vp6502();
extern bool checkIrq6502();
extern uint8_t memory_get_ram_bank();
extern uint8_t memory_get_rom_bank();

static void (*addrtable_c02[256])();
static void (*addrtable_c816[256])();
static void (*optable_c02[256])();
static void (*optable_c816[256])();

static const uint32_t ticktable_c02[256];
static const uint32_t ticktable_c816[256];

static void (**addrtable)();
static void (**optable)();
static const uint32_t *ticktable;
// static const char *mnemtable[256] = mnemtable_c816;
#define mnemtable mnemtable_c816

bool is_RMW(uint8_t opcode);

#include "support.h"
#include "modes.h"

void rockwell_warning(const char *instruction) {
    uint8_t pc_bank;

    if (opcode_addr < 0xa000) {
        pc_bank = 0;
    } else if (opcode_addr < 0xc000) {
        pc_bank = memory_get_ram_bank();
    } else {
        pc_bank = memory_get_rom_bank();
    }

    printf("Warning: encountered Rockwell instruction %s at $%02x:%04x.\n", instruction, pc_bank, opcode_addr);
    printf("\tFuture Commander X16 hardware may ship with a 65C816 CPU,\n");
    printf("\twhich does not support these instructions.\n");
    printf("\tThis will be the only warning given for Rockwell\n");
    printf("\tinstructions until the emulator is relaunched.\n");
    printf("\tPass -rockwell to the command line to suppress this warning.\n\n");

    warn_rockwell = false;
}

static uint8_t wrappedBankByte(uint32_t addr) {
    if (addrtable[opcode] == zp || addrtable[opcode] == zpx || addrtable[opcode] == zpy) {
        return 0;
    }
    else {
        return bank_byte(addr+1);
    }
}

static uint16_t getvalue(bool use16Bit) {
    if (addrtable[opcode] == acc) {
        return use16Bit ? regs.c : (uint16_t)regs.a;
    } else if (use16Bit) {
        return ((uint16_t)read6502(ea, bank_byte(ea)) | ((uint16_t)read6502(ea+1, wrappedBankByte(ea)) << 8));
    }
    return read6502(ea, bank_byte(ea));
}

__attribute__((unused)) static uint16_t getvalue16() {
    return((uint16_t)read6502(ea, bank_byte(ea)) | ((uint16_t)read6502(ea+1, wrappedBankByte(ea)) << 8));
}

static void putvalue(uint16_t saveval, bool use16Bit);

#include "instructions.h"
#include "65c02.h"
#include "tables.h"

bool is_RMW(uint8_t opcode) {
    return (optable[opcode] == asl || optable[opcode] == dec || 
            optable[opcode] == inc || optable[opcode] == lsr ||
            optable[opcode] == rol || optable[opcode] == ror ||
            optable[opcode] == trb || optable[opcode] == tsb);
}

static void putvalue(uint16_t saveval, bool use16Bit) {
    if (addrtable[opcode] == acc) {
        if (use16Bit) {
            regs.c = saveval;
        } else {
            regs.a = (uint8_t)(saveval & 0x00FF);
        }
    } else if (use16Bit) {
        if (is_RMW(opcode)) {
            // 16-bit RMW instructions write the HIGH byte first
            write6502(ea + 1, wrappedBankByte(ea), saveval >> 8);
            write6502(ea, bank_byte(ea), (saveval & 0x00FF));
        } else {
            write6502(ea, bank_byte(ea), (saveval & 0x00FF));
            write6502(ea + 1, wrappedBankByte(ea), saveval >> 8);
        }
    } else {
        write6502(ea, bank_byte(ea), (saveval & 0x00FF));
    }
}

static void log_tick_mismatch(uint64_t start_ticks, uint8_t start_rom_bank, uint8_t start_ram_bank, struct regs *start_regs);

static void hardware_interrupt(enum InterruptType vector) {
    uint64_t start_ticks = clockticks6502;

    struct regs start_regs = regs;
    uint8_t start_rom_bank = memory_get_rom_bank();
    uint8_t start_ram_bank = memory_get_ram_bank();

    opticks = 2; // 2 IO cycles before handling begins
    interrupt6502(vector);

    clockticks6502 += 7; // consumed by CPU to process interrupt
    if (!regs.e) clockticks6502++;

    log_tick_mismatch(start_ticks, start_rom_bank, start_ram_bank, &start_regs);

    if (regs.is65c816) clockticks6502 = start_ticks + opticks;
    waiting = 0;
}

void nmi6502() {
    hardware_interrupt(INT_NMI);
}

void update_irq_state(uint64_t active_tick) {
    bool is_active = checkIrq6502();
    if (regs.has_irq != is_active) {
        regs.has_irq = is_active;
        regs.irq_tick = active_tick;
    }
}

uint8_t callexternal = 0;
void (*loopexternal)();

static void real_step6502() {
    opticks = 0;
    uint8_t start_P = regs.status;
    regs.irq_bit_delay = false;
    opcode = read6502(regs.pc++, regs.k);

    if (regs.e) {
        regs.status |= FLAG_INDEX_WIDTH | FLAG_MEMORY_WIDTH;
    }

    penaltyop = 0;
    penaltyaddr = 0;
    penaltym = 0;
    penaltye = 0;
    penaltyn = 0;
    penaltyx = 0;
    penaltyb = 0;
    penaltyio = 0;
    penaltybcd = 0;

    (*addrtable[opcode])();
    (*optable[opcode])();
    clockticks6502 += ticktable[opcode];

    if (penaltyop && penaltyaddr) clockticks6502++;
    if (memory_16bit()) clockticks6502 += penaltym;
    if (index_16bit()) clockticks6502 += penaltyx;
    if (penaltyn && !regs.e) clockticks6502++;
    if (penaltye && regs.e) clockticks6502++;
    if (penaltyd) clockticks6502 ++;
    if (!regs.is65c816 && penaltybcd) clockticks6502++;
    clockticks6502 += penaltyb;
    clockticks6502 += penaltyio;

    instructions++;

    // If the irq status bit changed, but not by rti (0x40), then wait one more cycle before that
    // new status is effective (i.e. irq6502 has no effect until one more instruction runs)
    regs.irq_bit_delay = ((regs.status ^ start_P) & FLAG_INTERRUPT) && opcode != 0x40;

    if (callexternal) (*loopexternal)();
}

void exec6502(uint32_t tickcount) {
    while (tickcount > (uint32_t)INT_MAX) {
        exec6502(INT_MAX);
        tickcount -= INT_MAX;
    }

    // I'm not sure this is correct. In principle an interrupt could
    // occur before tickcount passes.
	if (waiting) {
		clockticks6502 += tickcount;
		clockgoal6502 = clockticks6502;
		return;
    }

    opcode_addr = regs.pc;

    clockgoal6502 += tickcount;

    while (clockticks6502 < clockgoal6502) {
        real_step6502();
        if (waiting) {
            clockticks6502 = clockgoal6502;
            break;
        }
    }
}

static void log_tick_mismatch(uint64_t start_ticks, uint8_t start_rom_bank, uint8_t start_ram_bank, struct regs *start_regs) {
    static bool loggedalready[65536] = {0};
    if (!loggedalready[opcode_addr] && clockticks6502 - start_ticks != opticks) {
        loggedalready[opcode_addr] = true;
        char bank[3] = "--";
        if (opcode_addr >= 0xc000) snprintf(bank, 3, "%02hhX", start_rom_bank);
        else if (opcode_addr >= 0xa000) snprintf(bank, 3, "%02hhX", start_ram_bank);
        fprintf(stderr, "tick mismatch! %s:%04hX: (P=%08b E=%d X=%04hX Y=%04hX, ea=%04hX) %.3s (%02hhX) opticks = %lu, computed = %lu\n",
                bank, opcode_addr, start_regs->status, start_regs->e, start_regs->x, start_regs->y, (uint16_t)ea,
                mnemtable[opcode], opcode, opticks, clockticks6502 - start_ticks);
        // fprintf(stderr, "\tpenaltyop: %d, penaltyaddr: %d, penaltym: %d, penaltyx: %d, penaltyn: %d, penaltye: %d\n", penaltyop, penaltyaddr, penaltym, penaltyx, penaltyn, penaltye);
    }
}

void step6502() {
    update_irq_state(clockticks6502);
    // if the irq pin was set active before the current cycle, handle the irq. or if it was set
    // inactive on this cycle, handle the irq anyway
    if ((regs.has_irq && regs.irq_tick < clockticks6502) || (!regs.has_irq && regs.irq_tick == clockticks6502)) {
        bool irq_enabled = !(regs.status & FLAG_INTERRUPT);
        if (irq_enabled != regs.irq_bit_delay) {
            hardware_interrupt(INT_IRQ);
        }
        waiting = 0;
    }

	if (waiting) {
		++clockticks6502;
		clockgoal6502 = clockticks6502;
		return;
	}

    struct regs start_regs = regs;
    uint8_t start_rom_bank = memory_get_rom_bank();
    uint8_t start_ram_bank = memory_get_ram_bank();
    opcode_addr = regs.pc;

    uint64_t start_ticks = clockticks6502;
    real_step6502();

    log_tick_mismatch(start_ticks, start_rom_bank, start_ram_bank, &start_regs);

    if (regs.is65c816) clockticks6502 = start_ticks + opticks;

    clockgoal6502 = clockticks6502;

}

void hookexternal(void *funcptr) {
    if (funcptr != (void *)NULL) {
        loopexternal = funcptr;
        callexternal = 1;
    } else callexternal = 0;
}

//  Fixes from http://6502.org/tutorials/65c02opcodes.html
//
//  65C02 Cycle Count differences.
//        ADC/SBC work differently in decimal mode.
//        The wraparound fixes may not be required.
