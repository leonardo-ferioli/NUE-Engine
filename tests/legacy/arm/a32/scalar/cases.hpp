// One or a few instructions each, with what they read and what has to be there afterwards. The numbers are worked out by hand from ARM's description of the instruction and
// from what is known of the processors (unaligned words, the base in a list), not taken from a program. guest.cpp makes a program of them for each processor, and run.cpp
// runs it; whoever has another way to run guest code can use the same list.
#pragma once
#include "a32_asm.hpp"

#include <functional>

namespace scalar {

using namespace arm_test;

enum : uint32_t { kV4 = 1, kV5 = 2, kV6 = 4, kAll = 7 };                    // ARM7TDMI, ARM946E-S, ARM11
inline constexpr uint32_t kData = 0x03000100, kDataBytes = 64;              // byte n is 0x80 + n
inline constexpr uint32_t kStack = kData + 0x30;                            // r13 at the start: what is pushed is seen too
inline constexpr uint32_t kReturn = 0xEFFFFFF0;                             // r14 at the start (kA32HostKey)
constexpr uint32_t at_start(int n) { return n == 13 ? kStack : n == 14 ? kReturn : 0x11111111u * uint32_t(n); }      // a register that the case does not give

struct Want { uint32_t where, value; bool place = false; };                 // `place`: the address of the case's first instruction is added
struct Case {
    std::string name;
    bool thumb = false;
    std::function<void(A32Asm&)> code;                                      // without the way back
    std::vector<uint32_t> in;                                               // r0, r1, ...
    std::string flags;                                                      // the ones that are set before: any of N Z C V
    std::vector<Want> out;                                                  // registers that are not what they were
    std::string flags_out;                                                  // the same after, and Q
    std::vector<Want> stored = {};                                          // words from kData on
};

inline std::vector<Case> cases(uint32_t cpu) {
    std::vector<Case> list;
    const auto arm = [&](uint32_t cpus, const char* name, std::function<void(A32Asm&)> code, std::vector<uint32_t> in, const char* flags, std::vector<Want> out, const char* flags_out,
                         std::vector<Want> stored = {}) { if (cpus & cpu) list.push_back({name, false, std::move(code), std::move(in), flags, std::move(out), flags_out, std::move(stored)}); };
    const auto thumb = [&](uint32_t cpus, const char* name, std::function<void(A32Asm&)> code, std::vector<uint32_t> in, const char* flags, std::vector<Want> out, const char* flags_out,
                           std::vector<Want> stored = {}) { if (cpus & cpu) list.push_back({name, true, std::move(code), std::move(in), flags, std::move(out), flags_out, std::move(stored)}); };
#define CODE [](A32Asm & a)
    constexpr uint32_t D = kData;

    // ---- data processing: results and flags
    arm(kAll, "adds_carry", CODE { a.dp(ADD, 0, 1, reg(2), true); }, {0, 0xFFFFFFFF, 1}, "NV", {{0, 0}}, "ZC");
    arm(kAll, "adds_overflow", CODE { a.dp(ADD, 0, 1, reg(2), true); }, {0, 0x7FFFFFFF, 1}, "ZC", {{0, 0x80000000}}, "NV");
    arm(kAll, "subs_equal", CODE { a.dp(SUB, 0, 1, imm(5), true); }, {0, 5}, "", {{0, 0}}, "ZC");
    arm(kAll, "subs_borrow", CODE { a.dp(SUB, 0, 1, imm(5), true); }, {0, 3}, "C", {{0, 0xFFFFFFFE}}, "N");
    arm(kAll, "subs_overflow", CODE { a.dp(SUB, 0, 1, imm(1), true); }, {0, 0x80000000}, "", {{0, 0x7FFFFFFF}}, "CV");
    arm(kAll, "rsbs", CODE { a.dp(RSB, 0, 1, imm(0), true); }, {0, 0x80000000}, "", {{0, 0x80000000}}, "NV");
    arm(kAll, "adcs_to_zero", CODE { a.dp(ADC, 0, 1, reg(2), true); }, {0, 0xFFFFFFFF, 0}, "C", {{0, 0}}, "ZC");
    arm(kAll, "adcs_signs_differ", CODE { a.dp(ADC, 0, 1, reg(2), true); }, {0, 0x7FFFFFFF, 0xFFFFFFFF}, "C", {{0, 0x7FFFFFFF}}, "C");
    arm(kAll, "adcs_no_carry", CODE { a.dp(ADC, 0, 1, reg(2), true); }, {0, 0x7FFFFFFF, 0}, "V", {{0, 0x7FFFFFFF}}, "");
    arm(kAll, "sbcs_borrow", CODE { a.dp(SBC, 0, 1, reg(2), true); }, {0, 5, 5}, "", {{0, 0xFFFFFFFF}}, "N");
    arm(kAll, "sbcs_no_borrow", CODE { a.dp(SBC, 0, 1, reg(2), true); }, {0, 5, 5}, "C", {{0, 0}}, "ZC");
    arm(kAll, "rscs", CODE { a.dp(RSC, 0, 1, reg(2), true); }, {0, 1, 3}, "", {{0, 1}}, "C");
    arm(kAll, "adc_keeps_flags", CODE { a.dp(ADC, 0, 1, reg(2)); }, {0, 2, 3}, "NC", {{0, 6}}, "NC");
    arm(kAll, "sbc", CODE { a.dp(SBC, 0, 1, imm(2)); }, {0, 10}, "", {{0, 7}}, "");
    arm(kAll, "rsc", CODE { a.dp(RSC, 0, 1, imm(10)); }, {0, 2}, "C", {{0, 8}}, "C");
    arm(kAll, "cmp", CODE { a.cmp(0, reg(1)); }, {1, 2}, "ZCV", {}, "N");
    arm(kAll, "cmn", CODE { a.dp(CMN, 0, 0, imm(1)); }, {0xFFFFFFFF}, "NV", {}, "ZC");
    arm(kAll, "tst_rotated", CODE { a.tst(1, imm(0x80000000)); }, {0, 0x80000001}, "ZV", {}, "NCV");
    arm(kAll, "tst_small", CODE { a.tst(1, imm(0x80)); }, {0, 0x7F}, "NCV", {}, "ZCV");
    arm(kAll, "teq", CODE { a.dp(TEQ, 0, 1, reg(2)); }, {0, 77, 77}, "C", {}, "ZC");
    arm(kAll, "teq_shifted", CODE { a.dp(TEQ, 0, 1, reg(2, LSR, 1)); }, {0, 0, 0xFFFFFFFF}, "", {}, "C");
    arm(kAll, "ands_keeps_carry", CODE { a.dp(AND, 0, 1, imm(0xFF), true); }, {0, 0x100}, "C", {{0, 0}}, "ZC");
    arm(kAll, "eor", CODE { a.dp(EOR, 0, 1, reg(2)); }, {0, 0xF0F0F0F0, 0xFFFF0000}, "ZCV", {{0, 0x0F0FF0F0}}, "ZCV");
    arm(kAll, "orr_same", CODE { a.orr(0, 0, imm(0x3FC00)); }, {1}, "", {{0, 0x3FC01}}, "");
    arm(kAll, "bic_shifted", CODE { a.dp(BIC, 0, 1, reg(2, LSL, 4)); }, {0, 0xFFFFFFFF, 0x0F}, "", {{0, 0xFFFFFF0F}}, "");
    arm(kAll, "mvns", CODE { a.dp(MVN, 0, 0, reg(1), true); }, {0, 0}, "ZV", {{0, 0xFFFFFFFF}}, "NV");
    arm(kAll, "mov_immediate", CODE { a.mov(0, imm(0xFF000000)); }, {}, "ZC", {{0, 0xFF000000}}, "ZC");
    arm(kAll, "movs_immediate_rotated", CODE { a.dp(MOV, 0, 0, imm(0xFF000000), true); }, {}, "Z", {{0, 0xFF000000}}, "NC");

    // ---- the shifter and its carry
    arm(kAll, "movs_lsl_1", CODE { a.dp(MOV, 0, 0, reg(1, LSL, 1), true); }, {0, 0x80000001}, "", {{0, 2}}, "C");
    arm(kAll, "movs_lsl_31", CODE { a.dp(MOV, 0, 0, reg(1, LSL, 31), true); }, {0, 1}, "C", {{0, 0x80000000}}, "N");
    arm(kAll, "movs_lsr_32", CODE { a.dp(MOV, 0, 0, reg(1, LSR, 32), true); }, {0, 0x80000000}, "", {{0, 0}}, "ZC");
    arm(kAll, "movs_asr_32", CODE { a.dp(MOV, 0, 0, reg(1, ASR, 32), true); }, {0, 0x80000000}, "", {{0, 0xFFFFFFFF}}, "NC");
    arm(kAll, "movs_asr_4", CODE { a.dp(MOV, 0, 0, reg(1, ASR, 4), true); }, {0, 0x7FFFFFF7}, "C", {{0, 0x07FFFFFF}}, "");
    arm(kAll, "movs_ror_4", CODE { a.dp(MOV, 0, 0, reg(1, ROR, 4), true); }, {0, 0x0000000F}, "", {{0, 0xF0000000}}, "NC");
    arm(kAll, "movs_rrx_out", CODE { a.dp(MOV, 0, 0, reg(1, ROR, 0), true); }, {0, 1}, "", {{0, 0}}, "ZC");
    arm(kAll, "movs_rrx_in", CODE { a.dp(MOV, 0, 0, reg(1, ROR, 0), true); }, {0, 2}, "C", {{0, 0x80000001}}, "N");
    arm(kAll, "add_rrx", CODE { a.dp(ADD, 0, 0, reg(1, ROR, 0)); }, {1, 4}, "C", {{0, 0x80000003}}, "C");
    arm(kAll, "movs_same_register", CODE { a.dp(MOV, 1, 0, reg(1, LSR, 1), true); }, {0, 3}, "", {{1, 1}}, "C");
    arm(kAll, "lsl_by_0", CODE { a.dp(MOV, 0, 0, by(1, LSL, 2), true); }, {0, 5, 0x100}, "C", {{0, 5}}, "C");          // the low byte is 0
    arm(kAll, "lsl_by_32", CODE { a.dp(MOV, 0, 0, by(1, LSL, 2), true); }, {0, 1, 32}, "", {{0, 0}}, "ZC");
    arm(kAll, "lsl_by_33", CODE { a.dp(MOV, 0, 0, by(1, LSL, 2), true); }, {0, 1, 33}, "C", {{0, 0}}, "Z");
    arm(kAll, "lsr_by_32", CODE { a.dp(MOV, 0, 0, by(1, LSR, 2), true); }, {0, 0x80000000, 32}, "", {{0, 0}}, "ZC");
    arm(kAll, "asr_by_40", CODE { a.dp(MOV, 0, 0, by(1, ASR, 2), true); }, {0, 0x80000000, 40}, "", {{0, 0xFFFFFFFF}}, "NC");
    arm(kAll, "ror_by_32", CODE { a.dp(MOV, 0, 0, by(1, ROR, 2), true); }, {0, 0x80000001, 32}, "", {{0, 0x80000001}}, "NC");
    arm(kAll, "ror_by_36", CODE { a.dp(MOV, 0, 0, by(1, ROR, 2), true); }, {0, 0x18, 36}, "", {{0, 0x80000001}}, "NC");
    arm(kAll, "add_shift_by_register", CODE { a.dp(ADD, 0, 1, by(2, LSL, 3)); }, {0, 1, 3, 4}, "", {{0, 49}}, "");
    arm(kAll, "adds_ignores_shifter_carry", CODE { a.dp(ADD, 0, 1, reg(2, LSL, 1), true); }, {0, 1, 0x80000000}, "", {{0, 1}}, "");

    // ---- pc as an operand: 8 further, 12 beside a shift by register
    arm(kAll, "mov_pc", CODE { a.mov(0, reg(15)); }, {}, "", {{0, 8, true}}, "");
    arm(kAll, "add_pc_immediate", CODE { a.add(0, 15, imm(0x100)); }, {}, "", {{0, 0x108, true}}, "");
    arm(kAll, "sub_pc_immediate", CODE { a.sub(0, 15, imm(4)); }, {}, "", {{0, 4, true}}, "");
    arm(kAll, "add_pc_shift", CODE { a.dp(ADD, 0, 15, by(1, LSL, 2)); }, {0, 3, 2}, "", {{0, 24, true}}, "");
    arm(kAll, "mov_pc_shift", CODE { a.dp(MOV, 0, 0, by(15, LSL, 1)); }, {0, 0}, "", {{0, 12, true}}, "");
    arm(kAll, "subs_pc", CODE { a.dp(SUB, 0, 15, reg(15), true); }, {}, "NV", {{0, 0}}, "ZC");

    // ---- flags that travel over several instructions
    arm(kAll, "carry_of_a_shift", CODE { a.dp(MOV, 0, 0, reg(1, LSL, 1), true); a.dp(ADC, 0, 0, imm(0)); }, {0, 0x80000001}, "", {{0, 3}}, "C");
    arm(kAll, "carry_past_a_shift_by_0", CODE { a.dp(ADD, 3, 3, reg(3), true); a.dp(MOV, 0, 0, by(1, LSL, 2), true); a.dp(ADC, 4, 4, imm(0)); }, {0, 5, 0, 0x80000000, 7}, "",
        {{0, 5}, {3, 0}, {4, 8}}, "CV");
    arm(kAll, "add_64", CODE { a.dp(ADD, 0, 0, reg(2), true); a.dp(ADC, 1, 1, reg(3), true); }, {0xFFFFFFFF, 1, 1, 2}, "", {{0, 0}, {1, 4}}, "");
    arm(kAll, "sub_64", CODE { a.dp(SUB, 0, 0, reg(2), true); a.dp(SBC, 1, 1, reg(3), true); }, {0, 5, 1, 2}, "", {{0, 0xFFFFFFFF}, {1, 2}}, "C");
    arm(kAll, "if_else", CODE { a.cmp(0, imm(5)); a.dp(ADD, 1, 1, imm(1), false, HI); a.dp(ADD, 2, 2, imm(1), false, LS); }, {7, 10, 20}, "", {{1, 11}}, "C");
    arm(kAll, "both_equal", CODE { a.cmp(0, imm(1)); a.dp(CMP, 0, 1, imm(2), true, EQ); a.mov(2, imm(9), EQ); }, {1, 2, 0}, "", {{2, 9}}, "ZC");
    arm(kAll, "first_differs", CODE { a.cmp(0, imm(1)); a.dp(CMP, 0, 1, imm(2), true, EQ); a.mov(2, imm(9), EQ); }, {0, 2, 0}, "", {}, "N");
    arm(kAll, "condition_fails", CODE { a.dp(ADD, 0, 0, imm(1), true, EQ); }, {0xFFFFFFFF}, "V", {}, "V");
    arm(kAll, "condition_of_a_result", CODE { a.dp(SUB, 0, 0, imm(1), true); a.mov(1, imm(1), EQ); a.mov(2, imm(1), NE); a.cmp(3, reg(3)); }, {1, 0, 0}, "", {{0, 0}, {1, 1}}, "ZC");

    // ---- multiplication
    arm(kAll, "mul", CODE { a.mul(0, 1, 2); }, {0, 0x10001, 0x10001}, "ZC", {{0, 0x00020001}}, "ZC");
    arm(kAll, "muls", CODE { a.mul(0, 1, 2, true); }, {0, 0xFFFFFFFF, 2}, "ZV", {{0, 0xFFFFFFFE}}, "NV");
    arm(kAll, "mul_same_register", CODE { a.mul(0, 0, 0); }, {9}, "", {{0, 81}}, "");
    arm(kAll, "mlas", CODE { a.mla(0, 1, 2, 3, true); }, {0, 3, 4, 0xFFFFFFF4}, "N", {{0, 0}}, "Z");
    arm(kAll, "umulls", CODE { a.mull(Long::UMULL, 0, 1, 2, 3, true); }, {0, 0, 0xFFFFFFFF, 0xFFFFFFFF}, "Z", {{0, 1}, {1, 0xFFFFFFFE}}, "N");
    arm(kAll, "umlals", CODE { a.mull(Long::UMLAL, 0, 1, 2, 3, true); }, {0xFFFFFFFF, 0, 1, 1}, "NZ", {{0, 0}, {1, 1}}, "");
    arm(kAll, "smulls", CODE { a.mull(Long::SMULL, 0, 1, 2, 3, true); }, {0, 0, 0xFFFFFFFF, 1}, "V", {{0, 0xFFFFFFFF}, {1, 0xFFFFFFFF}}, "NV");
    arm(kAll, "smlal", CODE { a.mull(Long::SMLAL, 0, 1, 2, 3); }, {4, 0, 0xFFFFFFFE, 3}, "Z", {{0, 0xFFFFFFFE}, {1, 0xFFFFFFFF}}, "Z");
    arm(kAll, "smulls_zero", CODE { a.mull(Long::SMULL, 0, 1, 2, 3, true); }, {1, 1, 0, 5}, "N", {{0, 0}, {1, 0}}, "Z");

    // ---- ARMv5TE: halves, saturation, leading zeros
    constexpr uint32_t kDsp = kV5 | kV6;
    arm(kDsp, "smulbb", CODE { a.smul(false, false, 0, 1, 2); }, {0, 0x0003FFFE, 0x7FFF0005}, "NZCV", {{0, 0xFFFFFFF6}}, "NZCV");
    arm(kDsp, "smultb", CODE { a.smul(true, false, 0, 1, 2); }, {0, 0x0003FFFE, 0x7FFF0005}, "", {{0, 15}}, "");
    arm(kDsp, "smulbt", CODE { a.smul(false, true, 0, 1, 2); }, {0, 0x0003FFFE, 0x7FFF0005}, "", {{0, 0xFFFF0002}}, "");
    arm(kDsp, "smultt", CODE { a.smul(true, true, 0, 1, 2); }, {0, 0x0003FFFE, 0x7FFF0005}, "", {{0, 0x17FFD}}, "");
    arm(kDsp, "smlabb_overflows", CODE { a.smla(false, false, 0, 1, 2, 3); }, {0, 0x8000, 0x8000, 0x40000000}, "", {{0, 0x80000000}}, "Q");
    arm(kDsp, "smlatt", CODE { a.smla(true, true, 0, 1, 2, 3); }, {0, 0x00020000, 0xFFFD0000, 10}, "", {{0, 4}}, "");
    arm(kDsp, "smlawb", CODE { a.smlaw(false, 0, 1, 2, 3); }, {0, 0x7FFFFFFF, 0x7FFF, 1}, "", {{0, 0x3FFF8000}}, "");
    arm(kDsp, "smulwt", CODE { a.smulw(true, 0, 1, 2); }, {0, 0xFFFFFFFF, 0x00010000}, "", {{0, 0xFFFFFFFF}}, "");
    arm(kDsp, "smlalbt", CODE { a.smlal(false, true, 0, 1, 2, 3); }, {0xFFFFFFFF, 1, 1, 0x00010000}, "", {{0, 0}, {1, 2}}, "");
    arm(kDsp, "qadd", CODE { a.saturate(Sat::QADD, 0, 1, 2); }, {0, 0x7FFFFFFF, 1}, "Z", {{0, 0x7FFFFFFF}}, "ZQ");
    arm(kDsp, "qadd_fits", CODE { a.saturate(Sat::QADD, 0, 1, 2); }, {0, 0x7FFFFFFE, 1}, "", {{0, 0x7FFFFFFF}}, "");
    arm(kDsp, "qsub", CODE { a.saturate(Sat::QSUB, 0, 1, 2); }, {0, 0x80000000, 1}, "", {{0, 0x80000000}}, "Q");
    arm(kDsp, "qdadd", CODE { a.saturate(Sat::QDADD, 0, 1, 2); }, {0, 0xFFFFFFFF, 0x40000000}, "", {{0, 0x7FFFFFFE}}, "Q");       // the doubling alone is too much
    arm(kDsp, "qdsub", CODE { a.saturate(Sat::QDSUB, 0, 1, 2); }, {0, 0, 3}, "", {{0, 0xFFFFFFFA}}, "");
    arm(kDsp, "q_stays", CODE { a.saturate(Sat::QADD, 0, 1, 1); a.saturate(Sat::QADD, 2, 3, 3); }, {0, 0x70000000, 0, 1}, "", {{0, 0x7FFFFFFF}, {2, 2}}, "Q");
    arm(kDsp, "clz", CODE { a.clz(0, 1); a.clz(2, 3); }, {0, 0x00010000, 0, 0}, "", {{0, 15}, {2, 32}}, "");

    // ---- single loads and stores
    arm(kAll, "ldr_offset", CODE { a.ldr(0, 1, 4); }, {0, D}, "", {{0, 0x87868584}}, "");
    arm(kAll, "ldr_post", CODE { a.mem(Mem::LDR, 0, 1, 4, At::Post); }, {0, D}, "", {{0, 0x83828180}, {1, D + 4}}, "");
    arm(kAll, "ldr_pre", CODE { a.mem(Mem::LDR, 0, 1, -4, At::Pre); }, {0, D + 8}, "", {{0, 0x87868584}, {1, D + 4}}, "");
    arm(kAll, "ldr_register", CODE { a.mem(Mem::LDR, 0, 1, reg(2, LSL, 2), At::Offset, false); }, {0, D + 16, 2}, "", {{0, 0x8B8A8988}}, "");
    arm(kAll, "ldr_post_register", CODE { a.mem(Mem::LDR, 0, 1, reg(2, LSR, 1), At::Post); }, {0, D, 24}, "", {{0, 0x83828180}, {1, D + 12}}, "");
    arm(kAll, "ldr_into_base", CODE { a.mem(Mem::LDR, 1, 1, 4, At::Post); }, {0, D}, "", {{1, 0x83828180}}, "");
    arm(kAll, "ldr_literal", CODE { a.ldr_value(0, 0x12345678); }, {}, "", {{0, 0x12345678}}, "");
    arm(kAll, "ldrt", CODE { a.word(0xE4B10008); }, {0, D}, "", {{0, 0x83828180}, {1, D + 8}}, "");                             // ldrt r0, [r1], #8
    arm(kAll, "ldrb", CODE { a.ldrb(0, 1, 5); }, {0, D}, "", {{0, 0x85}}, "");
    arm(kAll, "ldrsb", CODE { a.mem(Mem::LDRSB, 0, 1, 5); }, {0, D}, "", {{0, 0xFFFFFF85}}, "");
    arm(kAll, "ldrh_post", CODE { a.mem(Mem::LDRH, 0, 1, 2, At::Post); }, {0, D + 4}, "", {{0, 0x8584}, {1, D + 6}}, "");
    arm(kAll, "ldrsh_register", CODE { a.mem(Mem::LDRSH, 0, 1, reg(2)); }, {0, D, 6}, "", {{0, 0xFFFF8786}}, "");
    arm(kAll, "str", CODE { a.str(0, 1, 8); }, {0x01020304, D}, "NZCV", {}, "NZCV", {{8, 0x01020304}});
    arm(kAll, "str_pre_base", CODE { a.mem(Mem::STR, 1, 1, 4, At::Pre); }, {0, D}, "", {{1, D + 4}}, "", {{4, D}});              // the base as it was
    arm(kAll, "str_pc", CODE { a.str(15, 1, 0); }, {0, D}, "", {}, "", {{0, 12, true}});
    arm(kAll, "strh_post", CODE { a.mem(Mem::STRH, 0, 1, -2, At::Post); }, {0xAABBCCDD, D + 4}, "", {{1, D + 2}}, "", {{4, 0x8786CCDD}});
    arm(kAll, "strb_register", CODE { a.mem(Mem::STRB, 0, 1, reg(2, ASR, 1), At::Pre); }, {0xAABBCCDD, D, 6}, "", {{1, D + 3}}, "", {{0, 0xDD828180}});
    arm(kAll, "ldrne", CODE { a.mem(Mem::LDR, 0, 1, 0, At::Offset, NE); a.mem(Mem::LDR, 2, 1, 4, At::Post, EQ); }, {0, D, 0}, "", {{0, 0x83828180}}, "");
    arm(kAll, "swp", CODE { a.swp(0, 2, 1); }, {0, D + 4, 0x55667788}, "", {{0, 0x87868584}}, "", {{4, 0x55667788}});
    arm(kAll, "swpb_same", CODE { a.swp(2, 2, 1, true); }, {0, D + 5, 0x55667788}, "", {{2, 0x85}}, "", {{4, 0x87868884}});
    arm(kDsp, "ldrd", CODE { a.mem(Mem::LDRD, 2, 1, 8); }, {0, D, 0, 0}, "", {{2, 0x8B8A8988}, {3, 0x8F8E8D8C}}, "");
    arm(kDsp, "ldrd_post", CODE { a.mem(Mem::LDRD, 2, 1, 16, At::Post); }, {0, D, 0, 0}, "", {{1, D + 16}, {2, 0x83828180}, {3, 0x87868584}}, "");
    arm(kDsp, "strd_pre", CODE { a.mem(Mem::STRD, 2, 1, 8, At::Pre); }, {0, D, 1, 2}, "", {{1, D + 8}}, "", {{8, 1}, {12, 2}});
    arm(kDsp, "pld", CODE { a.pld(1, 4); }, {0, 3}, "N", {}, "N");

    // ---- addresses that are no multiple of the size
    arm(kV4 | kV5, "ldr_unaligned_turns", CODE { a.ldr(0, 1, 1); }, {0, D}, "", {{0, 0x80838281}}, "");
    arm(kV6, "ldr_unaligned_reads", CODE { a.ldr(0, 1, 1); }, {0, D}, "", {{0, 0x84838281}}, "");
    arm(kV4, "ldrh_odd_turns", CODE { a.ldrh(0, 1, 1); }, {0, D}, "", {{0, 0x80000081}}, "");
    arm(kV5, "ldrh_odd_aligns", CODE { a.ldrh(0, 1, 1); }, {0, D}, "", {{0, 0x8180}}, "");
    arm(kV6, "ldrh_odd_reads", CODE { a.ldrh(0, 1, 1); }, {0, D}, "", {{0, 0x8281}}, "");
    arm(kV4, "ldrsh_odd_is_a_byte", CODE { a.mem(Mem::LDRSH, 0, 1, 1); }, {0, D}, "", {{0, 0xFFFFFF81}}, "");
    arm(kV5, "ldrsh_odd_aligns", CODE { a.mem(Mem::LDRSH, 0, 1, 1); }, {0, D}, "", {{0, 0xFFFF8180}}, "");
    arm(kV6, "ldrsh_odd_reads", CODE { a.mem(Mem::LDRSH, 0, 1, 1); }, {0, D}, "", {{0, 0xFFFF8281}}, "");
    arm(kV4 | kV5, "str_unaligned_aligns", CODE { a.str(0, 1, 3); }, {0x01020304, D}, "", {}, "", {{0, 0x01020304}});
    arm(kV6, "str_unaligned_writes", CODE { a.str(0, 1, 2); }, {0x01020304, D}, "", {}, "", {{0, 0x03048180}, {4, 0x87860102}});
    arm(kV4 | kV5, "swp_unaligned_turns", CODE { a.swp(0, 2, 1); }, {0, D + 3, 0x01020304}, "", {{0, 0x82818083}}, "", {{0, 0x01020304}});
    arm(kV4 | kV5, "ldm_unaligned_aligns", CODE { a.ldm(1, 5, Block::IA, true); }, {0, D + 2, 0}, "", {{0, 0x83828180}, {1, D + 10}, {2, 0x87868584}}, "");
    arm(kV5, "ldrd_unaligned_aligns", CODE { a.mem(Mem::LDRD, 2, 1, 1); }, {0, D, 0, 0}, "", {{2, 0x83828180}, {3, 0x87868584}}, "");

    // ---- blocks
    arm(kAll, "ldmia", CODE { a.ldm(1, 0xD, Block::IA, true); }, {0, D, 0, 0}, "", {{0, 0x83828180}, {1, D + 12}, {2, 0x87868584}, {3, 0x8B8A8988}}, "");
    arm(kAll, "ldmib", CODE { a.ldm(1, 5, Block::IB); }, {0, D, 0}, "", {{0, 0x87868584}, {2, 0x8B8A8988}}, "");
    arm(kAll, "ldmda", CODE { a.ldm(1, 5, Block::DA, true); }, {0, D + 8, 0}, "", {{0, 0x87868584}, {1, D}, {2, 0x8B8A8988}}, "");
    arm(kAll, "ldmdb", CODE { a.ldm(1, 5, Block::DB, true); }, {0, D + 8, 0}, "", {{0, 0x83828180}, {1, D}, {2, 0x87868584}}, "");
    arm(kAll, "stmia", CODE { a.stm(1, 0xC, Block::IA); }, {0, D, 7, 8}, "", {}, "", {{0, 7}, {4, 8}});
    arm(kAll, "stmib", CODE { a.stm(1, 0xC, Block::IB, true); }, {0, D, 7, 8}, "", {{1, D + 8}}, "", {{4, 7}, {8, 8}});
    arm(kAll, "stmda", CODE { a.stm(1, 0xC, Block::DA, true); }, {0, D + 8, 7, 8}, "", {{1, D}}, "", {{4, 7}, {8, 8}});
    arm(kAll, "stmdb", CODE { a.stm(1, 0xC, Block::DB, true); }, {0, D + 8, 7, 8}, "", {{1, D}}, "", {{0, 7}, {4, 8}});
    arm(kAll, "stm_pc", CODE { a.stm(1, 0x8004, Block::IA); }, {0, D, 7}, "", {}, "", {{0, 7}, {4, 12, true}});
    arm(kAll, "push_pop", CODE { a.push(0x4003); a.mov(0, imm(0)); a.mov(14, imm(0)); a.pop(0x4005); }, {1, 2, 3}, "", {{2, 2}}, "", {{0x24, 1}, {0x28, 2}, {0x2C, kReturn}});
    arm(kAll, "ldmne", CODE { a.ldm(1, 1, Block::IA, true, false, NE); a.ldm(1, 4, Block::IA, true, false, EQ); }, {0, D, 0}, "Z", {{1, D + 4}, {2, 0x83828180}}, "Z");
    // The base in the list
    arm(kAll, "stm_base_first", CODE { a.stm(1, 6, Block::IA, true); }, {0, D, 9}, "", {{1, D + 8}}, "", {{0, D}, {4, 9}});
    arm(kV4 | kV6, "stm_base_later_is_new", CODE { a.stm(1, 3, Block::IA, true); }, {9, D}, "", {{1, D + 8}}, "", {{0, 9}, {4, D + 8}});
    arm(kV5, "stm_base_later_is_old", CODE { a.stm(1, 3, Block::IA, true); }, {9, D}, "", {{1, D + 8}}, "", {{0, 9}, {4, D}});
    arm(kAll, "ldm_base_last", CODE { a.ldm(1, 3, Block::IA, true); }, {0, D}, "", {{0, 0x83828180}, {1, 0x87868584}}, "");
    arm(kV4 | kV6, "ldm_base_first_is_loaded", CODE { a.ldm(1, 6, Block::IA, true); }, {0, D, 0}, "", {{1, 0x83828180}, {2, 0x87868584}}, "");
    arm(kV5, "ldm_base_first_is_moved", CODE { a.ldm(1, 6, Block::IA, true); }, {0, D, 0}, "", {{1, D + 8}, {2, 0x87868584}}, "");
    arm(kV4 | kV6, "ldm_base_alone_is_loaded", CODE { a.ldm(1, 2, Block::IA, true); }, {0, D}, "", {{1, 0x83828180}}, "");
    arm(kV5, "ldm_base_alone_is_moved", CODE { a.ldm(1, 2, Block::IA, true); }, {0, D}, "", {{1, D + 4}}, "");
    // Registers of user mode from IRQ mode. r13 there is another one
    arm(kAll, "block_of_user_registers", CODE {
        a.msr_control(0x92);
        a.mov(13, imm(1));
        a.stm(1, 0x6000, Block::IA, false, true);
        a.ldm(2, 0x2000, Block::IA, false, true);
        a.mov(0, reg(13));
        a.msr_control(0x1F);
    }, {0, D, D + 8}, "ZC", {{0, 1}, {13, 0x8B8A8988}}, "ZC", {{0, kStack}, {4, kReturn}});

    // ---- the status register, coprocessors, system calls. run.cpp has the other end of them
    arm(kAll, "mrs", CODE { a.mrs(0); }, {}, "ZC", {{0, 0x6000001F}}, "ZC");
    arm(kAll, "msr_flags", CODE { a.msr(8, 0); }, {0xF8000010}, "", {}, "NZCVQ");
    arm(kAll, "msr_flags_immediate", CODE { a.msr(8, imm(0x20000000)); }, {}, "NZV", {}, "C");
    arm(kAll, "msr_control_keeps_flags", CODE { a.msr(1, 0); a.mrs(1); }, {0xF00000DF}, "V", {{1, 0x100000DF}}, "V");
    arm(kAll, "saved_status", CODE {
        a.msr_control(0x92);
        a.msr(9, 0, true);
        a.mrs(1, true);
        a.msr_control(0x1F);
    }, {0x8023451F, 0}, "", {{1, 0x8000001F}}, "");
    arm(kAll, "svc", CODE { a.svc(0x123456); }, {}, "NV", {{0, 0x123456}}, "NV");
    arm(kDsp, "mrc", CODE { a.mrc(0, 15, 0, 1, 2, 3); }, {}, "Z", {{0, 0xA8F00123}}, "Z");
    arm(kDsp, "mrc_flags", CODE { a.mrc(15, 15, 0, 1, 2, 3); }, {}, "ZV", {}, "NC");                                            // four bits of it, and not Q
    arm(kDsp, "mcr", CODE { a.mcr(2, 15, 0, 7, 0, 4); }, {0, 0, 0x100}, "", {{5, 0x104}}, "");

    // ---- Thumb
    thumb(kAll, "t_lsl", CODE { a.t_lsl(0, 1, 4); }, {0, 0x10000001}, "V", {{0, 0x10}}, "CV");
    thumb(kAll, "t_lsl_0", CODE { a.t_lsl(0, 1, 0); }, {5, 0}, "NC", {{0, 0}}, "ZC");
    thumb(kAll, "t_lsr_32", CODE { a.t_lsr(0, 1, 32); }, {5, 0x80000000}, "", {{0, 0}}, "ZC");
    thumb(kAll, "t_asr", CODE { a.t_asr(0, 1, 1); }, {0, 0x80000001}, "", {{0, 0xC0000000}}, "NC");
    thumb(kAll, "t_add3", CODE { a.t_add3(0, 1, 2); }, {0, 1, 2}, "NZCV", {{0, 3}}, "");
    thumb(kAll, "t_sub3", CODE { a.t_sub3(0, 1, 2); }, {0, 1, 2}, "ZCV", {{0, 0xFFFFFFFF}}, "N");
    thumb(kAll, "t_add3i", CODE { a.t_add3i(0, 1, 7); }, {0, 0x7FFFFFF9}, "", {{0, 0x80000000}}, "NV");
    thumb(kAll, "t_sub3i", CODE { a.t_sub3i(0, 1, 1); }, {0, 1}, "", {{0, 0}}, "ZC");
    thumb(kAll, "t_mov", CODE { a.t_mov(0, 0); }, {5}, "NCV", {{0, 0}}, "ZCV");
    thumb(kAll, "t_cmp", CODE { a.t_cmp(1, 200); }, {0, 200}, "", {}, "ZC");
    thumb(kAll, "t_add", CODE { a.t_add(1, 255); }, {0, 0xFFFFFF01}, "", {{1, 0}}, "ZC");
    thumb(kAll, "t_sub", CODE { a.t_sub(1, 1); }, {0, 0x80000000}, "", {{1, 0x7FFFFFFF}}, "CV");
    thumb(kAll, "t_and", CODE { a.t_alu(Alu::AND, 0, 1); }, {0xF0F0F0F0, 0x0F0F0F0F}, "C", {{0, 0}}, "ZC");
    thumb(kAll, "t_eor", CODE { a.t_alu(Alu::EOR, 0, 1); }, {0xFF, 0x0F}, "Z", {{0, 0xF0}}, "");
    thumb(kAll, "t_lsl_by", CODE { a.t_alu(Alu::LSL, 0, 1); }, {1, 31}, "C", {{0, 0x80000000}}, "N");
    thumb(kAll, "t_lsr_by", CODE { a.t_alu(Alu::LSR, 0, 1); }, {0xFFFFFFFF, 33}, "C", {{0, 0}}, "Z");
    thumb(kAll, "t_asr_by", CODE { a.t_alu(Alu::ASR, 0, 1); }, {0x80000000, 32}, "", {{0, 0xFFFFFFFF}}, "NC");
    thumb(kAll, "t_adc", CODE { a.t_alu(Alu::ADC, 0, 1); }, {0xFFFFFFFE, 1}, "C", {{0, 0}}, "ZC");
    thumb(kAll, "t_sbc", CODE { a.t_alu(Alu::SBC, 0, 1); }, {1, 1}, "", {{0, 0xFFFFFFFF}}, "N");
    thumb(kAll, "t_ror_by", CODE { a.t_alu(Alu::ROR, 0, 1); }, {0xFF, 8}, "", {{0, 0xFF000000}}, "NC");
    thumb(kAll, "t_tst", CODE { a.t_alu(Alu::TST, 0, 1); }, {1, 2}, "NV", {}, "ZV");
    thumb(kAll, "t_neg", CODE { a.t_alu(Alu::NEG, 0, 1); }, {5, 1}, "C", {{0, 0xFFFFFFFF}}, "N");
    thumb(kAll, "t_neg_0", CODE { a.t_alu(Alu::NEG, 0, 1); }, {5, 0}, "", {{0, 0}}, "ZC");
    thumb(kAll, "t_cmp_registers", CODE { a.t_alu(Alu::CMP, 0, 1); }, {1, 2}, "", {}, "N");
    thumb(kAll, "t_cmn", CODE { a.t_alu(Alu::CMN, 0, 1); }, {0x7FFFFFFF, 1}, "C", {}, "NV");
    thumb(kAll, "t_orr", CODE { a.t_alu(Alu::ORR, 0, 1); }, {1, 0x80000000}, "", {{0, 0x80000001}}, "N");
    thumb(kAll, "t_mul", CODE { a.t_alu(Alu::MUL, 0, 1); }, {0xFFFF, 0x10001}, "Z", {{0, 0xFFFFFFFF}}, "N");
    thumb(kAll, "t_bic", CODE { a.t_alu(Alu::BIC, 0, 1); }, {0xFF, 0xF0}, "", {{0, 0x0F}}, "");
    thumb(kAll, "t_mvn", CODE { a.t_alu(Alu::MVN, 0, 1); }, {5, 0xFFFFFFFF}, "", {{0, 0}}, "Z");
    thumb(kAll, "t_add_high", CODE { a.t_add_any(0, 8); }, {1}, "NZCV", {{0, 0x88888889}}, "NZCV");
    thumb(kAll, "t_mov_high", CODE { a.t_mov_any(9, 1); }, {0, 42}, "N", {{9, 42}}, "N");
    thumb(kAll, "t_cmp_high", CODE { a.t_cmp_any(8, 0); }, {0x08888888}, "", {}, "NC");
    thumb(kAll, "t_add_pc", CODE { a.t_add_any(0, 15); }, {0x10}, "", {{0, 0x14, true}}, "");
    thumb(kAll, "t_adr_aligns", CODE { a.half(0x46C0); a.half(0xA001); }, {}, "C", {{0, 8, true}}, "C");                          // mov r8, r8; adr r0, #4 from an address that ends in 2
    thumb(kAll, "t_ldr_literal", CODE { a.t_ldr_value(0, 0xCAFEBABE); }, {}, "", {{0, 0xCAFEBABE}}, "");
    thumb(kAll, "t_ldr", CODE { a.t_mem(Mem::LDR, 0, 1, 8); }, {0, D}, "", {{0, 0x8B8A8988}}, "");
    thumb(kAll, "t_ldrb", CODE { a.t_mem(Mem::LDRB, 0, 1, 9); }, {0, D}, "", {{0, 0x89}}, "");
    thumb(kAll, "t_ldrh", CODE { a.t_mem(Mem::LDRH, 0, 1, 10); }, {0, D}, "", {{0, 0x8B8A}}, "");
    thumb(kAll, "t_ldrsb", CODE { a.t_mem(Mem::LDRSB, 0, 1, reg(2)); }, {0, D, 3}, "", {{0, 0xFFFFFF83}}, "");
    thumb(kAll, "t_ldrsh", CODE { a.t_mem(Mem::LDRSH, 0, 1, reg(2)); }, {0, D, 2}, "", {{0, 0xFFFF8382}}, "");
    thumb(kAll, "t_str", CODE { a.t_mem(Mem::STR, 0, 1, 4); a.t_mem(Mem::STRB, 0, 1, 1); a.t_mem(Mem::STRH, 0, 1, reg(2)); }, {0x01020304, D, 10}, "", {}, "",
        {{0, 0x83820480}, {4, 0x01020304}, {8, 0x03048988}});
    thumb(kAll, "t_stack", CODE { a.t_add_sp(-8); a.t_str_sp(0, 4); a.t_ldr_sp(1, 0); a.t_add_from_sp(2, 12); a.t_add_sp(8); }, {77, 0, 0}, "Z", {{1, 0xABAAA9A8}, {2, kStack + 4}}, "Z",
        {{0x2C, 77}});
    thumb(kAll, "t_push_pop", CODE { a.t_push(3, true); a.t_mov(0, 0); a.t_pop(0xD, false); }, {1, 2, 3, 4}, "", {{2, 2}, {3, kReturn}}, "Z", {{0x24, 1}, {0x28, 2}, {0x2C, kReturn}});
    thumb(kAll, "t_stm", CODE { a.t_stm(1, 5); }, {7, D, 8}, "", {{1, D + 8}}, "", {{0, 7}, {4, 8}});
    thumb(kAll, "t_ldm", CODE { a.t_ldm(1, 5); }, {0, D, 0}, "", {{0, 0x83828180}, {1, D + 8}, {2, 0x87868584}}, "");
    thumb(kAll, "t_ldm_base", CODE { a.t_ldm(1, 6); }, {0, D, 0}, "", {{1, 0x83828180}, {2, 0x87868584}}, "");                  // loaded, on all of them
    thumb(kV4 | kV6, "t_stm_base_is_new", CODE { a.t_stm(1, 3); }, {7, D}, "", {{1, D + 8}}, "", {{0, 7}, {4, D + 8}});
    thumb(kV5, "t_stm_base_is_old", CODE { a.t_stm(1, 3); }, {7, D}, "", {{1, D + 8}}, "", {{0, 7}, {4, D}});
    thumb(kV4 | kV5, "t_ldr_unaligned", CODE { a.t_ldr(0, 1); }, {0, D + 6}, "", {{0, 0x85848786}}, "");
    thumb(kAll, "t_svc", CODE { a.t_svc(0x12); }, {}, "C", {{0, 0x12}}, "C");
#undef CODE
    return list;
}

// What the processor refuses when it gets there: the console's host is told the address and the word, and the guest does not go on.
struct Refusal { std::string name; bool thumb; std::function<void(A32Asm&)> code; };
inline std::vector<Refusal> refusals(uint32_t cpu) {
    if (cpu == kV4) return {};                                              // all of them came with the ARMv5TE, and the decoder knows it
    return {{"stop_bkpt", false, [](A32Asm& a) { a.bkpt(0x1234); }},
            {"stop_t_bkpt", true, [](A32Asm& a) { a.t_bkpt(7); }},
            {"stop_cdp", false, [](A32Asm& a) { a.word(0xEE000E00); }},     // cdp p14, 0, c0, c0, c0, 0
            {"stop_ldc", false, [](A32Asm& a) { a.word(0xED915E01); }},     // ldc p14, c5, [r1, #4]
            {"stop_mrrc", false, [](A32Asm& a) { a.mrrc(0, 1, 15, 0, 2); }},
            {"stop_mcrr", false, [](A32Asm& a) { a.mcrr(0, 1, 15, 0, 2); }}};
}

// Every condition after every kind of instruction that sets flags, once with the flags read again at the end (they are stored) and once with nobody else reading them (the
// condition is written with what was compared). r3 is 1 when the condition holds. r0 and r1 are compared.
enum class Asks { Cmp, Cmn, Tst, Teq, Subs, Ands, Muls };
struct Question { std::string name; Asks kind; uint32_t cond; bool alone; };
inline std::vector<Question> questions() {
    static constexpr const char* kKinds[] = {"cmp", "cmn", "tst", "teq", "subs", "ands", "muls"};
    static constexpr const char* kConditions[] = {"eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le"};
    std::vector<Question> list;
    for (uint32_t kind = 0; kind < 7; ++kind)
        for (uint32_t cond = 0; cond < 14; ++cond)
            for (const bool alone : {false, true}) list.push_back({std::string("ask_") + kKinds[kind] + "_" + kConditions[cond] + (alone ? "_alone" : ""), Asks(kind), cond, alone});
    return list;
}
inline void ask(A32Asm& a, const Question& q) {
    a.mov(3, imm(0));
    switch (q.kind) {
        case Asks::Cmp: a.cmp(0, reg(1)); break;
        case Asks::Cmn: a.dp(CMN, 0, 0, reg(1)); break;
        case Asks::Tst: a.tst(0, reg(1)); break;
        case Asks::Teq: a.dp(TEQ, 0, 0, reg(1)); break;
        case Asks::Subs: a.subs(2, 0, reg(1)); break;
        case Asks::Ands: a.dp(AND, 2, 0, reg(1), true); break;
        case Asks::Muls: a.mul(2, 0, 1, true); break;
    }
    a.mov(3, imm(1), Cond(q.cond));
    if (q.alone) a.cmp(3, reg(3));
}

}  // namespace scalar
