#pragma once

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

// static bool rmw_opcodes[256] = {
//     [0x04] = true, // tsb
//     [0x06] = true, // asl
//     // [0x0a] = true, // asl
//     [0x0c] = true, // tsb
//     [0x0e] = true, // asl
//     [0x14] = true, // trb
//     [0x16] = true, // asl
//     [0x1c] = true, // trb
//     [0x1e] = true, // asl
//     [0x26] = true, // rol
//     // [0x2a] = true, // rol
//     [0x2e] = true, // rol
//     [0x36] = true, // rol
//     [0x3e] = true, // rol
//     [0x46] = true, // lsr
//     // [0x4a] = true, // lsr
//     [0x4e] = true, // lsr
//     [0x56] = true, // lsr
//     [0x5e] = true, // lsr
//     [0x66] = true, // ror
//     // [0x6a] = true, // ror
//     [0x6e] = true, // ror
//     [0x76] = true, // ror
//     [0x7e] = true, // ror
//     [0xc6] = true, // dec
//     [0xce] = true, // dec
//     [0xd6] = true, // dec
//     [0xde] = true, // dec
//     [0xe6] = true, // inc
//     [0xee] = true, // inc
//     [0xf6] = true, // inc
//     [0xfe] = true, // inc
// };

static inline bool is_rmw(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] == OPK_rmw;
}

static inline bool is_load(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_load;
}

static inline bool is_store(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_store;
}

static inline bool is_alu(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_alu;
}

static inline bool is_memwidth(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_memwidth;
}

static inline bool is_idxwidth(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_idxwidth;
}

static inline bool is_16bit(uint8_t opcode, bool is65c816, uint8_t status) {
    enum OPKIND opk = opkinds_c816[opcode];
    if (opk == OPK_ph16 || opk == OPK_pl16) return true;
    if (is_memwidth(opcode, is65c816) && !(status & FLAG_MEMORY_WIDTH)) return true;
    if (is_idxwidth(opcode, is65c816) && !(status & FLAG_INDEX_WIDTH)) return true;
    return false;
}

static inline bool is_int(uint8_t opcode, bool is65c816) {
    enum OPKIND opk = opkinds_c816[opcode];
    return opk == OPK_int;
}

static inline bool is_pull(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] & opkinds_pull;
}

static inline bool is_ret(uint8_t opcode, bool is65c816) {
    return opkinds_c816[opcode] == OPK_ret;
}
