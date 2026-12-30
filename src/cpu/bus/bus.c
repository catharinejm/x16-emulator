#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "registers.h"

#include "dummies.h"
#include "addrmodes.h"
#include "opcodepreds.h"

#include "tables.h"

#define log(MSG, ARGS...) fprintf(stderr, MSG, ##ARGS)

#define logln(MSG, ARGS...) log(MSG "\n", ##ARGS)

#ifdef assert
#undef assert
#endif
#define assert(EXPR)                                                    \
    do {                                                                \
        if (!(EXPR)) {                                                  \
            logln("%s:%d: ASSERTION FAILED: %s", __FILE__, __LINE__, #EXPR); \
            exit(1);                                                    \
        }                                                               \
    } while (0)

uint16_t address_pins;
uint8_t bank_pins;
// uint8_t data_pins;

union __attribute__((transparent_union)) VariableWidth {
    uint16_t val16;
    struct __attribute__((packed)) {
        uint8_t lo8;
        uint8_t hi8;
    };
};

union VariableWidth addrbuf_reg;
#define addrbuf addrbuf_reg.val16
#define addrbufl addrbuf_reg.lo8
#define addrbufh addrbuf_reg.hi8

union VariableWidth databuf;
// #define databuf databuf_reg.val16
// #define databufl databuf_reg.lo8
// #define databufh databuf_reg.hi8

union VariableWidth alu_output;

uint8_t blackhole;

typedef bool pin_t;

#define LOW false
#define HIGH true

#define IS_LOW(PIN) (!(PIN))
#define IS_HIGH(PIN) (PIN)

pin_t RWB = HIGH;
pin_t VDA = LOW;
pin_t VPA = LOW;
pin_t IRQB = HIGH;
// bool has_nmi; // true if NMI low edge detected
// pin_t NMIB; // current level, used for edge detection

bool has_irq;

extern struct regs regs;
extern uint8_t opcode;

extern uint8_t read6502(uint16_t address, uint8_t bank);
extern void write6502(uint16_t address, uint8_t bank, uint8_t value);

extern uint64_t clockticks6502;

__attribute__((unused))
static void(**addrtable)() = addrtable_c816;
static void(**optable)() = optable_c816;

static inline void setup_address(uint16_t address, uint8_t bank) {
    address_pins = address;
    bank_pins = bank;
}

static inline void set_read() {
    RWB = HIGH;
}

static inline void set_write() {
    RWB = LOW;
}

static inline void set_invalid_read() {
    set_read();
    VPA = LOW;
    VDA = LOW;
}

static inline void set_data_read() {
    set_read();
    VPA = LOW;
    VDA = HIGH;
}

static inline void set_program_read() {
    set_read();
    VPA = HIGH;
    VDA = LOW;
}

static inline void set_data_write() {
    set_write();
    VPA = LOW;
    VDA = HIGH;
}

static inline void set_program_write() {
    set_write();
    VPA = HIGH;
    VDA = LOW;
}

static inline void set_opcode_read() {
    set_read();
    VPA = HIGH;
    VDA = HIGH;
}

static void tick(uint8_t *data) {
    has_irq = IS_LOW(IRQB);

    clockticks6502++;
    if (IS_HIGH(RWB)) {
        *data = read6502(address_pins, bank_pins);
    }
    else {
        write6502(address_pins, bank_pins, *data);
    }
}

static inline void incr_data_address() {
    address_pins++;
    if (address_pins == 0) bank_pins++;
}

static inline void decsp() {
    if (regs.e)
        regs.spl--;
    else
        regs.sp--;
}

static inline void incsp() {
    if (regs.e)
        regs.spl++;
    else
        regs.sp++;
}

static inline void push(uint8_t *data) {
    setup_address(regs.sp, 0);
    decsp();
    set_data_write();
    tick(data);
}

#define C_shift 0
#define Z_shift 1
#define I_shift 2
#define D_shift 3
#define X_shift 4
#define M_shift 5
#define V_shift 6
#define N_shift 7

#define C_flag (1 << 0)
#define Z_flag (1 << 1)
#define I_flag (1 << 2)
#define D_flag (1 << 3)
#define X_flag (1 << 4)
#define M_flag (1 << 5)
#define V_flag (1 << 6)
#define N_flag (1 << 7)

#define P regs.status

#define FLAG_IS_SET(FLAG) (P & (FLAG))
#define FLAG_IS_CLEAR(FLAG) (!FLAG_IS_SET(FLAG))

#define A_IS_WIDE FLAG_IS_CLEAR(M_flag)
#define X_IS_WIDE FLAG_IS_CLEAR(X_flag)
#define Y_IS_WIDE X_IS_WIDE

#define LO_NIB(B) ((uint8_t)(B) & 0xF)
#define HI_NIB(B) ((uint8_t)(B) >> 4)

// static uint16_t dec_to_bin8(uint8_t dec)
// {
//     return LO_NIB(dec) + HI_NIB(dec) * 10;
// }

// static uint16_t bin_to_dec8(uint8_t bin)
// {
//     uint8_t ones = bin % 10;
//     uint8_t tens = (bin / 10) % 10;
//     uint8_t hundreds = (bin / 100) % 10;
//     uint16_t result = 0;
//     result += hundreds;
//     result <<= 4;
//     result += tens;
//     result <<= 4;
//     result += ones;
//     return result;
// }

static void carry_adder8(uint8_t *lhs, uint8_t rhs, uint8_t *status)
{
    uint16_t sum = 0;
    uint8_t sign_xor = !!((*lhs ^ rhs) & (1 << 7));
    // if (FLAG_IS_SET(D_flag)) {
    //     lhs = dec_to_bin8(lhs);
    //     rhs = dec_to_bin8(rhs);
    // }
    uint16_t carry = !!(*status & C_flag);
    sum = (uint16_t)*lhs + (uint16_t)rhs + carry;
    // if (FLAG_IS_SET(D_flag)) {
    //     sum = bin_to_dec8(sum);
    // }
    uint8_t c = !!(sum & (1 << 8));
    uint8_t n = !!(sum & (1 << 7));
    uint8_t z = !(uint8_t)sum;
    uint8_t v = c ^ n ^ sign_xor;
    uint8_t new_status = (c << C_shift) | (n << N_shift) | (v << V_shift) | (z << Z_shift);
    *status &= ~(status_mask);
    *status |= new_status;
    *lhs = (uint8_t)sum;
}

static void carry_adder16(uint16_t *lhs, uint16_t rhs, uint8_t *status)
{
    uint32_t sum = 0;
    uint8_t sign_xor = !!((*lhs & rhs) & (1 << 15));
    // if (FLAG_IS_SET(D_flag)) {
    //     lhs = dec_to_bin16(lhs);
    //     rhs = dec_to_bin16(rhs);
    // }
    uint32_t carry = !!(*status & C_flag);
    sum = (uint32_t)*lhs + (uint32_t)rhs + carry;
    // if (FLAG_IS_SET(D_flag)) {
    //     sum = bin_to_dec16(sum);
    // }
    uint8_t c = !!(sum & (1 << 16));
    uint8_t n = !!(sum & (1 << 15));
    uint8_t z = !(uint16_t)sum;
    uint8_t v = c ^ n ^ sign_xor;
    uint8_t new_status = (c << C_shift) | (n << N_shift) | (v << V_shift) | (z << Z_shift);
    *status &= ~(status_mask);
    *status |= new_status;
    *lhs = (uint16_t)sum;
}

void step_cpu() {
    assert(regs.is65c816);
    // if (has_irq) do_irq();
    setup_address(regs.pc++, regs.k);
    set_opcode_read();
    tick(&opcode);

    switch (insn_address_modes[opcode]) {
    case ADDR_ABS: {
        set_program_read(); // for next two ticks
        setup_address(regs.pc++, regs.k);
        tick(&addrbufl);
        setup_address(regs.pc++, regs.k);
        tick(&addrbufh);

        if (is_jmp(opcode, regs.is65c816)) {
            regs.pc = addrbuf;
        }
        else if (is_jsr(opcode, regs.is65c816)) {
            set_invalid_read();
            tick(&blackhole);

            push(&regs.pch);
            push(&regs.pcl);

            regs.pc = addrbuf;
        }
        else {
            setup_address(addrbuf, regs.db);
            optable[opcode]();
        }
        break;
    }
    default:
        logln("Unimplemented instruction: %s %s", insn_mnemonics[opcode], address_mode_strs[opcode]);
        exit(1);
    }

}

void adc() {
    // called with data address set, but not read/write
    set_data_read();
    tick(&databuf.lo8);
    if (A_IS_WIDE) {
        incr_data_address();
        tick(&databuf.hi8);
        carry_addr16(&regs.c, databuf.val16, &regs.status);
    }
    else {
        carry_addr8(&regs.a, databuf.lo8, &regs.status);
    }
}

void and() {
    set_data_read();
    tick(&databuf.lo8);
    regs.a &= databuf.lo8;
    uint8_t z = 0;
    uint8_t n = 0;
    if (A_IS_WIDE) {
        tick(&databuf.hi8);
        regs.b &= databuf.hi8;
        z = !regs.c;
        n = regs.b >> 7;
    }
    else {
        z = !regs.a;
        n = regs.a >> 7;
    }
    regs.status &= ~(N_flag | Z_flag);
    regs.status |= (n << N_shift) | (z << Z_shift);
}

int main() {
    return 0;
}
