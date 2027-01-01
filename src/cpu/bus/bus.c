#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpu/registers.h"
#include "dummies.h"
#include "opcodes.h"
// #include "addrmodes.h"
#include "tables.h"

#include "opcodepreds.h"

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

#define unimplemented()                                                 \
    do {                                                                \
        logln("%s:%d: %s not implemented", __FILE__, __LINE__, __FUNCTION__); \
        exit(1);                                                        \
    } while (0)

#define unreachable(MSG, ARGS...)                                       \
    do {                                                                \
        logln("%s:%d: reached unreachable case! " MSG, __FILE__, __LINE__, ##ARGS); \
        exit(1);                                                        \
    } while (0)

// TODO handle endianness
union __attribute__((transparent_union)) VariableWidth {
    uint16_t val16;
    struct __attribute__((packed)) {
        uint8_t lo8;
        uint8_t hi8;
    };
};

union __attribute__((transparent_union)) VariableWidthP {
    uint16_t *u16p;
    union VariableWidth *ptr;
};

// TODO handle endianness
union Address24 {
    uint32_t full : 24;
    struct __attribute__((packed)) {
        union {
            uint16_t addr;
            struct __attribute__((packed)) {
                uint8_t offset;
                uint8_t page;
            };
            uint16_t val16;
            struct __attribute__((packed)) {
                uint8_t lo8;
                uint8_t hi8;
            };
        };
        uint8_t bank;
    };
};

union Address24 address_pins;
// uint16_t address_pins;
// uint8_t bank_pins;
// uint8_t data_pins;

static union Address24 addrbuf;
static union VariableWidth databuf;

typedef bool pin_t;

#define LOW false
#define HIGH true

#define IS_LOW(PIN) (!(PIN))
#define IS_HIGH(PIN) (PIN)

pin_t RWB = HIGH;
pin_t VDA = LOW;
pin_t VPA = LOW;
pin_t IRQB = HIGH;
pin_t VPB = HIGH;
// bool has_nmi; // true if NMI low edge detected
// pin_t NMIB; // current level, used for edge detection

bool has_irq;

extern struct regs regs;
extern uint8_t opcode;
extern uint8_t waiting;

extern uint8_t read6502(uint16_t address, uint8_t bank);
extern void write6502(uint16_t address, uint8_t bank, uint8_t value);

extern uint64_t clockticks6502;

__attribute__((unused))
static void(**addrtable)() = addrtable_c816;
static void(**optable)() = optable_c816;
__attribute__((unused))
static enum OPKIND *opkinds = opkinds_c816;

static inline void setup_address(uint16_t address, uint8_t bank) {
    address_pins.addr = address;
    address_pins.bank = bank;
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

static inline void set_opcode_read() {
    set_read();
    VPA = HIGH;
    VDA = HIGH;
}

static void tick(uint8_t *data) {
    has_irq = IS_LOW(IRQB);

    clockticks6502++;
    if (IS_HIGH(RWB)) {
        *data = read6502(address_pins.addr, address_pins.bank);
    }
    else {
        write6502(address_pins.addr, address_pins.bank, *data);
    }
}

static inline void incr_program_address() {
    // rollover within bank
    address_pins.addr++;
    regs.pc++;
}

static inline void incr_data_address() {
    // increment addr and bank
    address_pins.full++;
}

static inline void decr_data_address() {
    // decrement addr and bank
    address_pins.full--;
}

static inline void vector_pull(uint16_t vector) {
    set_data_read();
    VPB = LOW;
    setup_address(vector, 0);
    tick(&regs.pcl);
    address_pins.addr++;
    tick(&regs.pch);
    VPB = HIGH;
}

static uint8_t blackhole;
static inline void io_cycle() {
    set_invalid_read();
    tick(&blackhole);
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

static inline void pull(uint8_t *data) {
    incsp();
    setup_address(regs.sp, 0);
    set_data_read();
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

#define B_flag X_flag

#define P regs.status

#define FLAG_IS_SET(FLAG) (P & (FLAG))
#define FLAG_IS_CLEAR(FLAG) (!FLAG_IS_SET(FLAG))

#define A_IS_WIDE FLAG_IS_CLEAR(M_flag)
#define X_IS_WIDE FLAG_IS_CLEAR(X_flag)
#define Y_IS_WIDE X_IS_WIDE

#define LO_NIB(B) ((uint8_t)(B) & 0xF)
#define HI_NIB(B) ((uint8_t)(B) >> 4)

static uint16_t dec_to_bin8(uint8_t dec)
{
    return LO_NIB(dec) + HI_NIB(dec) * 10;
}

static uint16_t bin_to_dec8(uint8_t bin)
{
    uint8_t ones = bin % 10;
    uint8_t tens = (bin / 10) % 10;
    uint8_t hundreds = (bin / 100) % 10;
    uint16_t result = 0;
    result += hundreds;
    result <<= 4;
    result += tens;
    result <<= 4;
    result += ones;
    return result;
}

static void carry_adder8(uint8_t *lhs, uint8_t rhs, uint8_t *status)
{
    uint16_t sum = 0;
    if (*status & D_flag) {
        *lhs = dec_to_bin8(*lhs);
        rhs = dec_to_bin8(rhs);
    }
    uint8_t sign_xor = !!((*lhs ^ rhs) & (1 << 7));
    uint16_t carry = !!(*status & C_flag);
    sum = (uint16_t)*lhs + (uint16_t)rhs + carry;
    if (*status & D_flag) {
        sum = bin_to_dec8(sum);
    }
    uint8_t c = !!(sum & (1 << 8));
    uint8_t n = !!(sum & (1 << 7));
    uint8_t z = !(uint8_t)sum;
    uint8_t v = c ^ n ^ sign_xor;
    uint8_t new_status = (c << C_shift) | (n << N_shift) | (v << V_shift) | (z << Z_shift);
    *status &= ~(C_flag | N_flag | V_flag | Z_flag);
    *status |= new_status;
    *lhs = (uint8_t)sum;
}

static uint16_t dec_to_bin16(union VariableWidth dec)
{
    return
        LO_NIB(dec.lo8) +
        HI_NIB(dec.lo8) * 10 +
        LO_NIB(dec.hi8) * 100 +
        HI_NIB(dec.hi8) * 1000;
}

static uint32_t bin_to_dec16(uint16_t bin)
{
    uint8_t ones = bin % 10;
    uint8_t tens = (bin / 10) % 10;
    uint8_t hundreds = (bin / 100) % 10;
    uint8_t thousands = (bin / 1000) % 10;
    uint8_t ten_thousands = (bin / 10000) % 10;
    uint32_t result = 0;
    result += ten_thousands;
    result <<= 4;
    result += thousands;
    result <<= 4;
    result += hundreds;
    result <<= 4;
    result += tens;
    result <<= 4;
    result += ones;
    return result;
}

static void carry_adder16(uint16_t *lhs, uint16_t rhs, uint8_t *status)
{
    uint32_t sum = 0;
    if (*status & D_flag) {
        *lhs = dec_to_bin16(*lhs);
        rhs = dec_to_bin16(rhs);
    }
    uint8_t sign_xor = !!((*lhs & rhs) & (1 << 15));
    uint32_t carry = !!(*status & C_flag);
    sum = (uint32_t)*lhs + (uint32_t)rhs + carry;
    if (*status & D_flag) {
        sum = bin_to_dec16(sum);
    }
    uint8_t c = !!(sum & (1 << 16));
    uint8_t n = !!(sum & (1 << 15));
    uint8_t z = !(uint16_t)sum;
    uint8_t v = c ^ n ^ sign_xor;
    uint8_t new_status = (c << C_shift) | (n << N_shift) | (v << V_shift) | (z << Z_shift);
    *status &= ~(C_flag | N_flag | V_flag | Z_flag);
    *status |= new_status;
    *lhs = (uint16_t)sum;
}

void nmi6502() { unimplemented(); }

// TODO irq6502() should probably be implemented by the client, returning true if IRQB is pulled
void irq6502() {
    IRQB = LOW;
}

void reset6502(bool c816) {
    assert(c816);
    vector_pull(0xFFFC);
    regs.c = 0;
    regs.x = 0;
    regs.y = 0;
    regs.dp = 0;
    regs.sp = 0x1FD;
    regs.e = 1;
    regs.k = 0;
    regs.db = 0;
    if (c816) {
        regs.status |= FLAG_INDEX_WIDTH | FLAG_MEMORY_WIDTH;
        regs.is65c816 = true;
        // ticktable = ticktable_c816;
        optable = optable_c816;
        addrtable = addrtable_c816;
    } else {
        // TODO: I think FLAG_BREAK should also be set. php always has xx11xxxx on 65C02
        // regs.status |= FLAG_CONSTANT;
        // regs.is65c816 = false;
        // ticktable = ticktable_c02;
        // optable = optable_c02;
        // addrtable = addrtable_c02;
    }
    regs.status |= I_flag;
    regs.status &= ~D_flag;
    regs.irq_bit_delay = false;
    waiting = 0;
}

void increment_wrap_at_page_boundary(union VariableWidthP value) {
    if (regs.e) value.ptr->lo8++;
    else value.ptr->val16++;
}

void decrement_wrap_at_page_boundary(union VariableWidthP value) {
    if (regs.e) value.ptr->lo8--;
    else value.ptr->val16--;
}

uint16_t direct_page_add(union VariableWidth offset) {
    union VariableWidth newdp = { .val16 = regs.dp };
    if (regs.e && regs.dpl == 0)
        newdp.lo8 += offset.lo8;
    else
        newdp.val16 += offset.val16;
    return newdp.val16;
}

enum InterruptType {
    INT_COP = 0x4,
    INT_BRK = 0x6,
    INT_NMI = 0xA,
    INT_IRQ = 0xE
};

void interrupt6502(enum InterruptType vector) {
    if (!regs.e) push(&regs.k);
    regs.k = 0;
    push(&regs.pch);
    push(&regs.pcl);
    uint8_t status = regs.status;
    if (regs.e) {
        status &= ~B_flag;
        if (vector == INT_BRK) {
            status |= B_flag;
            vector = INT_IRQ;
        }
    }
    push(&status);
    regs.status |= I_flag;
    regs.status &= ~D_flag;
    vp6502();
    vector_pull((regs.e ? 0xFFF0 : 0xFFE0) + (uint16_t)vector);
}

void hardware_interrupt(enum InterruptType vector) {
    setup_address(regs.pc, regs.k);
    set_opcode_read();
    tick(&blackhole); // first IO cycle appears as valid opcode read
    io_cycle(); // second IO cycle is invalid
    interrupt6502(vector);
}

void step6502() {
    assert(regs.is65c816);

    if (has_irq) {
        hardware_interrupt(INT_IRQ);
        // Not really correct, but current implementation treats IRQ as edge trigger.
        IRQB = HIGH;
    }

    if (waiting) io_cycle();
    else {
        opcode_addr = regs.pc;
        setup_address(regs.pc, regs.k);
        set_opcode_read();
        tick(&opcode);
        // incr_program_address();

        addrtable[opcode]();

        regs.pc++;
    }
}

void adc() {
    if (A_IS_WIDE) {
        carry_adder16(&regs.c, databuf.val16, &regs.status);
    }
    else {
        carry_adder8(&regs.a, databuf.lo8, &regs.status);
    }
}

enum BITOP {
    BIT_AND,
    BIT_OR,
    BIT_XOR,
};

static void bitop(union VariableWidthP regp, bool is_16bit, enum BITOP op, uint8_t *status) {
    uint8_t z = 0;
    uint8_t n = 0;
    union VariableWidth *reg = regp.ptr;
    union VariableWidth result = { .val16 = 0 };
    switch (op) {
    case BIT_AND:
        result.val16 = reg->val16 & databuf.val16;
        break;
    case BIT_OR:
        result.val16 = reg->val16 | databuf.val16;
        break;
    case BIT_XOR:
        result.val16 = reg->val16 ^ databuf.val16;
        break;
    }
    if (is_16bit) {
        z = !result.val16;
        n = result.val16 >> 15;
        reg->val16 = result.val16;
    }
    else {
        z = !result.lo8;
        n = result.lo8 >> 7;
        reg->lo8 = result.lo8;
    }
    *status &= ~(N_flag | Z_flag);
    *status |= (n << N_shift) | (z << Z_shift);
}

void and() {
    bitop(&regs.c, A_IS_WIDE, BIT_AND, &regs.status);
}

void bit() {
    uint8_t status = 0;
    union VariableWidth accum = { .val16 = regs.c };
    bitop(&accum, A_IS_WIDE, BIT_AND, &status);
    regs.status &= ~Z_flag;
    regs.status |= status & Z_flag;
    if (opcode != 0x89 /* immediate */) {
        uint8_t nv = (A_IS_WIDE ? databuf.hi8 : databuf.lo8) & 0xc0;
        regs.status &= ~(N_flag | V_flag);
        regs.status |= nv;
    }
}

static void compare(union VariableWidth reg, bool is_16bit) {
    uint8_t status = regs.status & (M_flag | X_flag);
    status |= C_flag;
    if (A_IS_WIDE)
        carry_adder16(&reg.val16, ~databuf.val16, &status);
    else
        carry_adder8(&reg.lo8, ~databuf.lo8, &status);
    status &= ~V_flag; // .v is not set by cmp
    regs.status &= ~(N_flag | Z_flag | C_flag);
    regs.status |= status;
}

void cmp() {
    compare(regs.c, A_IS_WIDE);
}

void cpx() {
    compare(regs.x, X_IS_WIDE);
}

void cpy() {
    compare(regs.y, Y_IS_WIDE);
}

void eor() {
    bitop(&regs.c, A_IS_WIDE, BIT_XOR, &regs.status);
}

void ora() {
    bitop(&regs.c, A_IS_WIDE, BIT_OR, &regs.status);
}

void asl() {
    regs.status &= ~C_flag;
    rol();
}

static void do_branch(bool taken) {
    if (taken) {
        io_cycle();
        uint16_t newpc = (int)regs.pc + (int8_t)databuf.lo8;
        if (regs.pch != (newpc >> 8)) io_cycle();
    }
}

void brk() {
    interrupt6502(INT_BRK);
}

void bcc() { do_branch(~regs.status & C_flag); }
void bcs() { do_branch( regs.status & C_flag); }
void beq() { do_branch( regs.status & Z_flag); }
void bmi() { do_branch( regs.status & N_flag); }
void bne() { do_branch(~regs.status & Z_flag); }
void bpl() { do_branch(~regs.status & N_flag); }
void bra() { do_branch(true); }

void brl() {
    regs.pc += databuf.val16;
    io_cycle();
}

void bvc() { do_branch(~regs.status & V_flag); }
void bvs() { do_branch( regs.status & V_flag); }

void clc() { regs.status &= ~C_flag; }
void cld() { regs.status &= ~D_flag; }
void cli() { regs.status &= ~I_flag; }
void clv() { regs.status &= ~V_flag; }

void cop() {
    interrupt6502(INT_COP);
}

enum INCDEC {
    DEC = -1,
    INC = 1,
};

static void incdec(bool is_16bit, enum INCDEC op) {
    uint8_t n = 0;
    uint8_t z = 0;
    if (is_16bit) {
        databuf.val16 += op;
        n = databuf.val16 >> 15;
        z = !databuf.val16;
    }
    else {
        databuf.lo8 += op;
        n = databuf.lo8 >> 7;
        z = !databuf.lo8;
    }
    regs.status &= ~(N_flag | Z_flag);
    regs.status |= (n << N_shift) | (z << Z_shift);
}

void dec() {
    incdec(A_IS_WIDE, DEC);
}

void dex() {
    databuf.val16 = regs.x;
    incdec(X_IS_WIDE, DEC);
    regs.x = databuf.val16;
}

void dey() {
    databuf.val16 = regs.y;
    incdec(Y_IS_WIDE, DEC);
    regs.y = databuf.val16;
}

void inc() {
    incdec(A_IS_WIDE, INC);
}

void inx() {
    databuf.val16 = regs.x;
    incdec(X_IS_WIDE, INC);
    regs.x = databuf.val16;
}

void iny() {
    databuf.val16 = regs.y;
    incdec(Y_IS_WIDE, INC);
    regs.y = databuf.val16;
}

void jml() { unimplemented(); } // these are not implemented
void jmp() { unimplemented(); } // these are not implemented
void jsl() { unimplemented(); } // these are not implemented
void jsr() { unimplemented(); } // these are not implemented

void lda() {
    if (A_IS_WIDE)
        regs.c = databuf.val16;
    else
        regs.a = databuf.lo8;
}

void ldx() {
    if (X_IS_WIDE)
        regs.x = databuf.val16;
    else
        regs.xl = databuf.lo8;
}

void ldy() {
    if (Y_IS_WIDE)
        regs.y = databuf.val16;
    else
        regs.yl = databuf.lo8;
}

void lsr() {
    regs.status &= ~C_flag;
    ror();
}

static void block_move_step() {
    uint8_t dba = addrbuf.lo8;
    uint8_t sba = addrbuf.hi8;
    setup_address(regs.x, sba);
    set_data_read();
    uint8_t byte;
    tick(&byte);
    setup_address(regs.y, dba);
    set_data_write();
    tick(&byte);
    io_cycle();
    io_cycle();
}

void mvn() {
    block_move_step();
    regs.c--;
    regs.x++;
    regs.y++;
}

void mvp() {
    block_move_step();
    regs.c--;
    regs.x--;
    regs.y--;
}

void nop() { }

void pea() {
    push(&databuf.hi8);
    push(&databuf.lo8);
}

void pei() {
    push(&addrbuf.hi8);
    push(&addrbuf.lo8);
}

void per() {
    union VariableWidth newpc = { .val16 = regs.pc + databuf.val16 };
    push(&newpc.hi8);
    push(&newpc.lo8);
}

void pha() {
    if (A_IS_WIDE) push(&regs.b);
    push(&regs.a);
}

void phb() { push(&regs.db); }
void phd() {
    push(&regs.dph);
    push(&regs.dpl);
}
void phk() { push(&regs.k); }
void php() { push(&regs.status); }
void phx() {
    if (X_IS_WIDE) push(&regs.xh);
    push(&regs.xl);
}
void phy() {
    if (Y_IS_WIDE) push(&regs.yh);
    push(&regs.yl);
}
void pla() {
    pull(&regs.a);
    if (A_IS_WIDE) pull(&regs.b);
}
void plb() { pull(&regs.db); }

void pld() {
    pull(&regs.dpl);
    pull(&regs.dph);
}

void plp() {
    pull(&regs.status);
    if (regs.e) {
        regs.status |= (M_flag | X_flag);
    }
}

void plx() {
    pull(&regs.xl);
    if (X_IS_WIDE) pull(&regs.xh);
}

void ply() {
    pull(&regs.yl);
    if (Y_IS_WIDE) pull(&regs.yh);
}

void rep() {
    regs.status &= ~databuf.lo8;
}

void rol() {
    uint8_t c = 0;
    uint8_t z = 0;
    uint8_t n = 0;
    if (A_IS_WIDE) {
        c = databuf.val16 >> 15;
        databuf.val16 <<= 1;
        z = !databuf.val16;
        n = databuf.val16 >> 15;
    }
    else {
        c = databuf.lo8 >> 7;
        databuf.lo8 <<= 1;
        z = !databuf.lo8;
        n = databuf.lo8 >> 7;
    }
    databuf.lo8 |= regs.status & C_flag;
    regs.status &= ~(N_flag | Z_flag | C_flag);
    regs.status |= (n << N_shift) | (z << Z_shift) | (c << C_shift);
}

void ror() {
    uint8_t c = 0;
    uint8_t z = 0;
    uint8_t n = 0;
    c = databuf.lo8 & 1;
    if (A_IS_WIDE) {
        databuf.val16 >>= 1;
        databuf.val16 |= (uint16_t)regs.status << 15;
        z = !databuf.val16;
        n = databuf.val16 >> 15;
    }
    else {
        databuf.lo8 >>= 1;
        databuf.lo8 |= regs.status << 7;
        z = !databuf.lo8;
        n = databuf.lo8 >> 7;
    }
    regs.status &= ~(N_flag | Z_flag | C_flag);
    regs.status |= (n << N_shift) | (z << Z_shift) | (c << C_shift);
}

void rti() {
    pull(&regs.status);
    pull(&regs.pcl);
    pull(&regs.pch);
    if (!regs.e) pull(&regs.k);
    regs.pc--;
}

void rtl() {
    pull(&regs.pcl);
    pull(&regs.pch);
    pull(&regs.k);
}

void rts() {
    pull(&regs.pcl);
    pull(&regs.pch);
}

void sbc() {
    if (A_IS_WIDE) {
        carry_adder16(&regs.c, ~databuf.val16, &regs.status);
    }
    else {
        carry_adder8(&regs.a, ~databuf.lo8, &regs.status);
    }
}

void sec() { regs.status |= C_flag; }
void sed() { regs.status |= D_flag; }
void sei() { regs.status |= I_flag; }

void sep() {
    regs.status |= databuf.lo8;
}

void sta() {
    databuf.val16 = regs.c;
}

void dbg() { unimplemented(); }

void stx() {
    databuf.val16 = regs.x;
}

void sty() {
    databuf.val16 = regs.y;
}

void stz() {
    databuf.val16 = 0;
}

void tax() {
    if (X_IS_WIDE) regs.x = regs.c;
    else regs.xl = regs.a;
}

void tay() {
    if (X_IS_WIDE) regs.y = regs.c;
    else regs.yl = regs.a;
}

void tcd() {
    regs.dp = regs.c;
}

void tcs() {
    if (regs.e) regs.spl = regs.a;
    else regs.sp = regs.c;
}

void tdc() {
    regs.c = regs.dp;
}

void trb() {
    uint8_t z = 0;
    if (A_IS_WIDE) {
        z = !(regs.c & databuf.val16);
        databuf.val16 &= ~regs.c;
    }
    else {
        z = !(regs.a & databuf.lo8);
        databuf.lo8 &= ~regs.a;
    }
    regs.status &= ~Z_flag;
    regs.status |= z << Z_shift;
}

void tsb() {
    uint8_t z = 0;
    if (A_IS_WIDE) {
        z = !(regs.c & databuf.val16);
        databuf.val16 |= regs.c;
    }
    else {
        z = !(regs.a & databuf.lo8);
        databuf.lo8 |= regs.a;
    }
    regs.status &= ~Z_flag;
    regs.status |= z << Z_shift;
}

void tsc() {
    regs.c = regs.sp;
}

void tsx() {
    if (X_IS_WIDE) regs.x = regs.sp;
    else regs.xl = regs.spl;
}

void txa() {
    if (A_IS_WIDE) regs.c = regs.x;
    else regs.a = regs.xl;
}

void txs() {
    if (X_IS_WIDE) regs.sp = regs.x;
    else regs.spl = regs.xl;
}

void txy() { regs.y = regs.x; }

void tya() {
    if (A_IS_WIDE) regs.c = regs.y;
    else regs.a = regs.yl;
}

void tyx() { regs.x = regs.y; }

void wai() {
    // io_cycle();
    waiting = 1;
}

void wdm() { }

void xba() {
    io_cycle();
    uint8_t temp = regs.a;
    regs.a = regs.b;
    regs.b = temp;
}

void xce() {
    uint8_t e = regs.e;
    regs.e = regs.status & C_flag;
    regs.status &= ~C_flag;
    regs.status |= e;
    if (regs.e) {
        regs.status |= (M_flag | X_flag);
    }
}

// addr modes

static void tick_data() {
    tick(&databuf.lo8);
    if (is_16bit(opcode, regs.is65c816, regs.status)) {
        incr_data_address();
    }
}

static void tick_data_hi_lo() {
    if (is_16bit(opcode, regs.is65c816, regs.status)) {
        tick(&databuf.hi8);
        decr_data_address();
    }
    tick(&databuf.lo8);
}

static void tick_abs_address() {
    incr_program_address();
    set_program_read();
    tick(&addrbuf.lo8);
    incr_program_address();
    tick(&addrbuf.hi8);
}

static void tick_immediate(bool is_16bit) {
    incr_program_address();
    set_program_read();
    databuf.val16 = 0;
    tick(&databuf.lo8);
    if (is_16bit) {
        incr_program_address();
        tick(&databuf.hi8);
    }
}

static void run_standard_op() { // alu, rmw, load, store
    // Called with data address set up
    if (is_alu(opcode, regs.is65c816) || is_load(opcode, regs.is65c816) || is_rmw(opcode, regs.is65c816)) {
        set_data_read();
        tick_data();
    }

    optable[opcode]();

    if (is_rmw(opcode, regs.is65c816)) {
        io_cycle();
        set_data_write();
        tick_data_hi_lo();
    }
    else if (is_store(opcode, regs.is65c816)) {
        set_data_write();
        tick_data();
    }
}

void absl() { // absolute long
    tick_abs_address();

    if (is_jsr(opcode, regs.is65c816)) {
        push(&regs.k);
        io_cycle();
    }

    incr_program_address();
    tick(&addrbuf.bank);

    if (is_jsr(opcode, regs.is65c816)) {
        push(&regs.pch);
        push(&regs.pcl);
    }
    if (is_jsr(opcode, regs.is65c816) || is_jmp(opcode, regs.is65c816)) {
        regs.k = addrbuf.bank;
        regs.pc = addrbuf.val16 - 1;
        return;
    }

    setup_address(addrbuf.addr, addrbuf.bank);
    run_standard_op();
}

void abslx() {  // absolute long, X
    tick_abs_address();
    incr_program_address();
    tick(&addrbuf.bank);

    addrbuf.full += regs.x;

    setup_address(addrbuf.addr, addrbuf.bank);
    run_standard_op();
}

void abso() { //absolute
    tick_abs_address();

    if (is_jmp(opcode, regs.is65c816)) {
        regs.pc = addrbuf.addr - 1;
        return;
    }

    if (is_jsr(opcode, regs.is65c816)) {
        io_cycle();

        push(&regs.pch);
        push(&regs.pcl);

        regs.pc = addrbuf.addr - 1;
        return;
    }

    setup_address(addrbuf.addr, regs.db);
    run_standard_op();
}

static void abs_index(union VariableWidth index) {
    union VariableWidth offset = { .val16 = (uint16_t)addrbuf.lo8 + (uint16_t)index.lo8 };

    // Setup possibly invalid read, if the offset crossed a page (i.e. has a carry)
    if (is_rmw(opcode, regs.is65c816) || is_store(opcode, regs.is65c816) || X_IS_WIDE || offset.hi8 > 0) {
        union VariableWidth invalid_addr = { .hi8 = addrbuf.hi8, .lo8 = offset.lo8 };
        setup_address(invalid_addr.val16, regs.db);
        io_cycle();
    }
    // add the high byte, carrying through to the bank
    addrbuf.bank = regs.db;
    addrbuf.full += offset.val16;
    setup_address(addrbuf.addr, addrbuf.bank);
}

void absx() { //absolute,X
    tick_abs_address();
    abs_index(regs.x);
    run_standard_op();
}

void absy() { //absolute,Y
    tick_abs_address();
    abs_index(regs.y);
    run_standard_op();
}

void acc() { //accumulator
    io_cycle();
    databuf.val16 = regs.c;
    optable[opcode]();
    if (A_IS_WIDE)
        regs.c = databuf.val16;
    else
        regs.a = databuf.lo8;
}

void aindl() {  // [addr]    uint16_t eahelp, eahelp2
    ind();
    // at end if ind() we're in data read, with address pointing to hi byte of address in bank 0
    address_pins.addr++;
    tick(&regs.k);
}

void ainx() {  // absolute indexed branch
    incr_program_address();
    set_program_read();
    tick(&addrbuf.lo8);
    if (is_jsr(opcode, regs.is65c816)) {
        push(&regs.pch);
        push(&regs.pcl);
    }
    incr_program_address();
    tick(&addrbuf.hi8);

    io_cycle();

    addrbuf.val16 += regs.x;
    setup_address(addrbuf.val16, regs.k);
    set_program_read();
    tick(&regs.pcl);
    address_pins.addr++; // don't use incr_program_address(), it increments pc
    tick(&regs.pch);
    regs.pc--;
}

void bmv() { // block move
    tick_abs_address(); // not really address, but lo8 will be dest bank and hi8 will be source bank
    optable[opcode]();
    if (regs.c < 0xFFFF) regs.pc -= 3; // rerun this instruction until .C rolls over to $FFFF
}

void imm16() { // pea
    tick_immediate(true);
    optable[opcode]();
}
void imm8() {
    tick_immediate(false);
    optable[opcode]();
}

void immm() { //immediate, 16bit if M = 0
    tick_immediate(A_IS_WIDE);
    optable[opcode]();
}

void immx() { //immediate, 16bit if X = 0
    tick_immediate(X_IS_WIDE);
    optable[opcode]();
}

void imp() { //implied
    io_cycle();
    if (is_pull(opcode, regs.is65c816) || is_ret(opcode, regs.is65c816)) io_cycle();
    optable[opcode]();
}

void imp8() {  // brk / cop / wdm & some 65C02 NOPs
    incr_program_address();
    set_program_read();
    tick(&blackhole);
    optable[opcode]();
}

void ind() {  //indirect - used for jmp, which assumes the pointer is in bank 0!
    tick_abs_address();

    setup_address(addrbuf.val16, 0);
    set_data_read();
    tick(&regs.pcl);
    address_pins.addr++; // wrap around within bank 0
    tick(&regs.pch);
}

static void base_dp_addr() {
    incr_program_address();
    set_program_read();
    addrbuf.val16 = 0;
    tick(&addrbuf.lo8);
    if (regs.dp & 0xFF) io_cycle();
    addrbuf.addr += regs.dp;
}

static void dp_ind_addr() {
    setup_address(addrbuf.addr, 0);
    set_data_read();
    tick(&addrbuf.lo8);
    if (regs.e && regs.dpl == 0)
        address_pins.lo8++; // stay in dp
    else
        address_pins.addr++; // stay in bank 0
    tick(&addrbuf.hi8);
}

void ind0() { // (zp)
    base_dp_addr();
    dp_ind_addr();
    run_standard_op();
}

void ind0p() { // (zp) used by PEI, which doesn't do wraparound calculations
    base_dp_addr();
    setup_address(addrbuf.addr, 0);
    set_data_read();
    tick(&addrbuf.lo8);
    address_pins.addr++;
    tick(&addrbuf.hi8);
    optable[opcode]();
}

static void dp_ind_long(uint16_t offset) {
    base_dp_addr();
    dp_ind_addr();
    address_pins.addr++;
    tick(&addrbuf.bank);
    addrbuf.full += offset;
    setup_address(addrbuf.addr, addrbuf.bank);
    run_standard_op();
}

void indl0() { // [dp]
    dp_ind_long(0);
}

void indly() { // [dp],Y
    dp_ind_long(regs.y);
}

static void dp_add_offset(union VariableWidth offset) {
    io_cycle();
    // wrap at page boundaries in emulation mode if .DP is page aligned
    if (regs.e && regs.dpl == 0)
        addrbuf.lo8 += offset.lo8;
    else
        addrbuf.addr += offset.val16;
}

void indx() { // (indirect,X)
    base_dp_addr();

    dp_add_offset(regs.x);

    dp_ind_addr();

    setup_address(addrbuf.addr, regs.db);
    run_standard_op();
}

void indy() { // (indirect),Y
    base_dp_addr();
    dp_ind_addr();

    abs_index(regs.y);
    run_standard_op();
}

void rel() { //relative for branch ops (8-bit immediate value, sign-extended)
    tick_immediate(false);
    optable[opcode]();
}

void rel16() {
    tick_immediate(true);
    optable[opcode]();
}

static void sr_address() {
    incr_program_address();
    set_program_read();
    addrbuf.val16 = 0;
    tick(&addrbuf.lo8);
    io_cycle();
    addrbuf.addr += regs.sp; // stay in bank 0
}

void sr() { // offset,S
    sr_address();
    setup_address(addrbuf.addr, 0);
    run_standard_op();
}

void sridy() { // (offset,S),Y
    sr_address();
    setup_address(addrbuf.addr, 0);
    set_data_read();
    tick(&addrbuf.lo8);
    address_pins.addr++; // stay in bank 0
    tick(&addrbuf.hi8);

    // add y index, carrying through to bank
    addrbuf.bank = regs.db;
    addrbuf.full += regs.y;
    setup_address(addrbuf.addr, addrbuf.bank);
    run_standard_op();
}

void zp() { // zero-page
    base_dp_addr();
    setup_address(addrbuf.val16, 0);
    run_standard_op();
}

void zprel() { unimplemented(); } // zero-page, relative for branch ops (8-bit immediatel value, sign-extended) - only used for the 65C02's Rockwell extensions

void zpx() { //zero-page,X
    base_dp_addr();
    dp_add_offset(regs.x);
    setup_address(addrbuf.addr, 0);
    run_standard_op();
}

void zpy() { //zero-page,Y
    base_dp_addr();
    dp_add_offset(regs.y);
    setup_address(addrbuf.addr, 0);
    run_standard_op();
}
