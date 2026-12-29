// Random straight code for make_sequences.cpp: one instruction after the other, any of the ones that generated functions treat differently, with operands that keep the
// program inside its own memory (guest_block.hpp).
//
// The manuals leave some flags undefined after some instructions, and a translation may leave there what it likes. `defined` says which ones have a value; an
// instruction that reads another flag gets a comparison in front, and one that slips through ends the program.
#pragma once
#include "guest_block.hpp"
#include "support/assembler.hpp"

namespace nue::x64test {

enum : uint32_t { kFlagC = 1u << 0, kFlagP = 1u << 2, kFlagA = 1u << 4, kFlagZ = 1u << 6, kFlagS = 1u << 7, kFlagO = 1u << 11, kFlagsAll = kFlagC | kFlagP | kFlagA | kFlagZ | kFlagS | kFlagO };
inline constexpr uint32_t kConditionReads[8] = {kFlagO, kFlagC, kFlagZ, kFlagC | kFlagZ, kFlagS, kFlagP, kFlagS | kFlagO, kFlagZ | kFlagS | kFlagO};

class InstructionMaker {
public:
    Assembler a;
    Random random{0x9E3779B97F4A7C15ull};
    uint32_t defined = 0;                    // the status flags that have a value here
    uint32_t general = 0, vectors = 0;       // the registers that may be written here, as bits
    bool system_v = true;
    unsigned instructions = 0;
    bool used[ZYDIS_MNEMONIC_MAX_VALUE + 1] = {};

    bool may(uint32_t registers) const { return (registers & ~general) == 0; }
    Label constants = 0;                     // floats in the code, none of them 0

    // One instruction, with what it means for the flags. False: there is no such form.
    bool op(ZydisMnemonic m, std::initializer_list<Operand> operands = {}, ZydisInstructionAttributes prefixes = 0) {
        const size_t start = a.bytes.size();
        if (!a.encode(m, operands, prefixes)) return false;
        account(start);
        return true;
    }
    void raw(std::initializer_list<uint8_t> bytes) { const size_t start = a.bytes.size(); a.raw(bytes); account(start); }
    void want(uint32_t flags) {
        if (flags & ~defined) op(ZYDIS_MNEMONIC_CMP, {gpr(32, read()), gpr(32, read())});
        if (flags & ~defined) wrong("the decoder does not say what cmp does to the flags");
    }

    unsigned read() { unsigned n; do n = random.below(16); while (n == kSp); return n; }
    unsigned write() { unsigned n; do n = random.below(16); while (!(general >> n & 1)); return n; }
    unsigned vector() { return random.below(16); }
    unsigned written_vector() { unsigned n; do n = random.below(16); while (!(vectors >> n & 1)); return n; }
    Operand memory(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RBX, int64_t(random.below(2048 / bytes)) * bytes - 1024); }
    Operand fixed(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RBX, kFixed + int64_t(random.below(256 / bytes)) * bytes); }

    void instruction() {
        const unsigned kind = random.below(32);
        const size_t start = a.bytes.size();
        do {
            if (kind < 7) arithmetic(); else if (kind < 12) move(); else if (kind < 15) one_operand(); else if (kind < 18) shift(); else if (kind < 20) bits();
            else if (kind < 21) with_index(); else if (kind < 26) vector_integers(); else if (kind < 29) vector_avx(); else floats(false);
        } while (a.bytes.size() == start);
    }

    void arithmetic() {
        static constexpr ZydisMnemonic kAll[] = {ZYDIS_MNEMONIC_ADD, ZYDIS_MNEMONIC_SUB, ZYDIS_MNEMONIC_AND, ZYDIS_MNEMONIC_OR, ZYDIS_MNEMONIC_XOR, ZYDIS_MNEMONIC_CMP, ZYDIS_MNEMONIC_TEST,
                                                 ZYDIS_MNEMONIC_ADC, ZYDIS_MNEMONIC_SBB, ZYDIS_MNEMONIC_IMUL, ZYDIS_MNEMONIC_XADD, ZYDIS_MNEMONIC_CMPXCHG};
        const ZydisMnemonic m = random.any(kAll);
        const unsigned size = 8u << random.below(4);
        if (m == ZYDIS_MNEMONIC_ADC || m == ZYDIS_MNEMONIC_SBB) want(kFlagC);
        if (random.one_in(10)) { const unsigned n = write(); op(m == ZYDIS_MNEMONIC_XOR || m == ZYDIS_MNEMONIC_SUB || m == ZYDIS_MNEMONIC_SBB ? m : ZYDIS_MNEMONIC_XOR, {gpr(32, n), gpr(32, n)}); return; }
        if (m == ZYDIS_MNEMONIC_IMUL) {
            const unsigned wide = 16u << random.below(3);
            if (random.one_in(2)) op(m, {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())});
            else op(m, {gpr(wide, write()), gpr(wide, read()), imm(int8_t(random.next()))});
            return;
        }
        if (m == ZYDIS_MNEMONIC_XADD) { op(m, {gpr(size, write()), gpr(size, write())}); return; }
        if (m == ZYDIS_MNEMONIC_CMPXCHG) { if (may(1u << kAx)) op(m, {random.one_in(2) ? memory(size / 8) : gpr(size, write()), gpr(size, read())}); return; }
        const int64_t number = size == 8 ? int8_t(random.next()) : size == 16 ? int16_t(random.next()) : random.one_in(2) ? int8_t(random.next()) : int32_t(random.next());
        switch (random.below(6)) {
        case 0: case 1: op(m, {gpr(size, write()), gpr(size, read())}); break;
        case 2: op(m, {gpr(size, write()), memory(size / 8)}); break;                       // not for test
        case 3: op(m, {memory(size / 8), gpr(size, read())}); break;
        case 4: op(m, {gpr(size, write()), imm(number)}); break;
        default: op(m, {memory(size / 8), imm(number)}); break;
        }
    }

    void move() {
        static constexpr ZydisMnemonic kSet[16] = {ZYDIS_MNEMONIC_SETO, ZYDIS_MNEMONIC_SETNO, ZYDIS_MNEMONIC_SETB, ZYDIS_MNEMONIC_SETNB, ZYDIS_MNEMONIC_SETZ, ZYDIS_MNEMONIC_SETNZ, ZYDIS_MNEMONIC_SETBE,
            ZYDIS_MNEMONIC_SETNBE, ZYDIS_MNEMONIC_SETS, ZYDIS_MNEMONIC_SETNS, ZYDIS_MNEMONIC_SETP, ZYDIS_MNEMONIC_SETNP, ZYDIS_MNEMONIC_SETL, ZYDIS_MNEMONIC_SETNL, ZYDIS_MNEMONIC_SETLE, ZYDIS_MNEMONIC_SETNLE};
        static constexpr ZydisMnemonic kMoveIf[16] = {ZYDIS_MNEMONIC_CMOVO, ZYDIS_MNEMONIC_CMOVNO, ZYDIS_MNEMONIC_CMOVB, ZYDIS_MNEMONIC_CMOVNB, ZYDIS_MNEMONIC_CMOVZ, ZYDIS_MNEMONIC_CMOVNZ,
            ZYDIS_MNEMONIC_CMOVBE, ZYDIS_MNEMONIC_CMOVNBE, ZYDIS_MNEMONIC_CMOVS, ZYDIS_MNEMONIC_CMOVNS, ZYDIS_MNEMONIC_CMOVP, ZYDIS_MNEMONIC_CMOVNP, ZYDIS_MNEMONIC_CMOVL, ZYDIS_MNEMONIC_CMOVNL,
            ZYDIS_MNEMONIC_CMOVLE, ZYDIS_MNEMONIC_CMOVNLE};
        static constexpr ZydisRegister kHigh[] = {ZYDIS_REGISTER_AH, ZYDIS_REGISTER_CH, ZYDIS_REGISTER_DH};
        const unsigned size = 8u << random.below(4), wide = 16u << random.below(3), c = random.below(16);
        const ZydisRegister base = gpr_register(64, read()), index = gpr_register(64, read());
        switch (random.below(16)) {
        case 0: op(ZYDIS_MNEMONIC_MOV, {gpr(size, write()), gpr(size, read())}); break;
        case 1: op(ZYDIS_MNEMONIC_MOV, {gpr(size, write()), memory(size / 8)}); break;
        case 2: op(ZYDIS_MNEMONIC_MOV, {memory(size / 8), gpr(size, read())}); break;
        case 3: op(ZYDIS_MNEMONIC_MOV, {gpr(wide, write()), imm(int16_t(random.next()))}); break;
        case 4: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVZX : ZYDIS_MNEMONIC_MOVSX, {gpr(wide, write()), random.one_in(2) ? gpr(8, read()) : memory(1)}); break;
        case 5: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVZX : ZYDIS_MNEMONIC_MOVSX, {gpr(wide, write()), random.one_in(2) ? gpr(16, read()) : memory(2)}); break;
        case 6: op(ZYDIS_MNEMONIC_MOVSXD, {gpr(64, write()), random.one_in(2) ? gpr(32, read()) : memory(4)}); break;
        case 7: case 8: op(ZYDIS_MNEMONIC_LEA, {gpr(32u << random.below(2), write()), mem(8, base, int8_t(random.next()), index, 1u << random.below(4))}); break;
        case 9: op(ZYDIS_MNEMONIC_XCHG, {gpr(size, write()), gpr(size, write())}); break;
        case 10: op(ZYDIS_MNEMONIC_BSWAP, {gpr(32u << random.below(2), write())}); break;
        case 11: want(kConditionReads[c / 2]); op(kSet[c], {random.one_in(4) ? memory(1) : gpr(8, write())}); break;
        case 12: want(kConditionReads[c / 2]); op(kMoveIf[c], {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())}); break;
        case 13: {
            const unsigned to = random.below(3);
            if (may(1u << to)) op(ZYDIS_MNEMONIC_MOV, {reg(kHigh[to]), random.one_in(2) ? reg(kHigh[random.below(3)]) : memory(1)});
            break;
        }
        case 14: op(ZYDIS_MNEMONIC_MOVBE, {gpr(wide, write()), memory(wide / 8)}); break;
        default:                             // over the stack, with something between
            op(ZYDIS_MNEMONIC_PUSH, {gpr(64, read())});
            if (random.one_in(2)) arithmetic();
            op(ZYDIS_MNEMONIC_POP, {gpr(64, write())});
            break;
        }
    }

    void one_operand() {
        static constexpr ZydisMnemonic kOne[] = {ZYDIS_MNEMONIC_INC, ZYDIS_MNEMONIC_DEC, ZYDIS_MNEMONIC_NEG, ZYDIS_MNEMONIC_NOT};
        static constexpr ZydisMnemonic kExtend[] = {ZYDIS_MNEMONIC_CBW, ZYDIS_MNEMONIC_CWDE, ZYDIS_MNEMONIC_CDQE, ZYDIS_MNEMONIC_CWD, ZYDIS_MNEMONIC_CDQ, ZYDIS_MNEMONIC_CQO};
        const unsigned size = 8u << random.below(4);
        const bool ax = may(1u << kAx), pair = may(1u << kAx | 1u << kDx);
        switch (random.below(12)) {
        case 0: case 1: case 2: op(random.any(kOne), {gpr(size, write())}); break;
        case 3: op(random.any(kOne), {memory(size / 8)}); break;
        case 4: if (pair) op(random.one_in(2) ? ZYDIS_MNEMONIC_MUL : ZYDIS_MNEMONIC_IMUL, {gpr(size, read())}); break;
        case 5: if (pair) op(random.any(kExtend)); break;
        case 6: op(ZYDIS_MNEMONIC_STC); break;
        case 7: want(kFlagC); op(random.one_in(2) ? ZYDIS_MNEMONIC_CMC : ZYDIS_MNEMONIC_CLC); break;
        case 8: if (ax) { want(kFlagsAll); op(ZYDIS_MNEMONIC_LAHF); } break;
        case 9: op(ZYDIS_MNEMONIC_SAHF); break;
        default:                             // all of them, kept over something that writes others
            if (random.one_in(3)) break;
            want(kFlagsAll);
            op(ZYDIS_MNEMONIC_PUSHFQ);
            arithmetic();
            op(ZYDIS_MNEMONIC_POPFQ);
            defined = kFlagsAll;
            break;
        }
    }

    // What a count does to the flags is not in Zydis's tables: nothing at all when it is 0, and only by 1 the overflow means something.
    void shift() {
        static constexpr ZydisMnemonic kShift[] = {ZYDIS_MNEMONIC_SHL, ZYDIS_MNEMONIC_SHR, ZYDIS_MNEMONIC_SAR}, kRotate[] = {ZYDIS_MNEMONIC_ROL, ZYDIS_MNEMONIC_ROR},
                                       kThrough[] = {ZYDIS_MNEMONIC_RCL, ZYDIS_MNEMONIC_RCR}, kDouble[] = {ZYDIS_MNEMONIC_SHLD, ZYDIS_MNEMONIC_SHRD};
        const unsigned size = 8u << random.below(4), wide = 16u << random.below(3), count = 1 + random.below(size - 1);
        const Operand to = random.one_in(4) ? memory(size / 8) : gpr(size, write()), cl = gpr(8, kCx);
        const uint32_t results = kFlagC | kFlagZ | kFlagS | kFlagP;
        uint32_t after = defined;
        const size_t start = a.bytes.size();
        switch (random.below(8)) {
        case 0: case 1: op(random.any(kShift), {to, imm(count)}); after = (after & ~(kFlagO | kFlagA)) | results | (count == 1 ? kFlagO : 0u); break;
        case 2: case 3: op(random.any(kShift), {to, cl}); after &= ~(kFlagO | kFlagA) & ~(size < 32 ? kFlagC : 0u); break;
        case 4: op(random.any(kRotate), {to, imm(count)}); after = (after & ~kFlagO) | kFlagC; break;
        case 5: op(random.any(kRotate), {to, cl}); after &= ~kFlagO; break;
        case 6: want(kFlagC); after = defined; op(random.any(kThrough), {to, imm(count)}); after = (after & ~kFlagO) | kFlagC; break;
        default: op(random.any(kDouble), {gpr(wide, write()), gpr(wide, read()), imm(1 + random.below(wide - 1))}); after = (after & ~(kFlagO | kFlagA)) | results; break;
        }
        if (a.bytes.size() != start) defined = after;
    }

    void bits() {
        static constexpr ZydisMnemonic kTest[] = {ZYDIS_MNEMONIC_BT, ZYDIS_MNEMONIC_BTS, ZYDIS_MNEMONIC_BTR, ZYDIS_MNEMONIC_BTC},
                                       kCount[] = {ZYDIS_MNEMONIC_POPCNT, ZYDIS_MNEMONIC_LZCNT, ZYDIS_MNEMONIC_TZCNT, ZYDIS_MNEMONIC_BSF, ZYDIS_MNEMONIC_BSR},
                                       kLowest[] = {ZYDIS_MNEMONIC_BLSI, ZYDIS_MNEMONIC_BLSR, ZYDIS_MNEMONIC_BLSMSK};
        const unsigned wide = 16u << random.below(3), size = 32u << random.below(2);
        switch (random.below(6)) {
        case 0: op(random.any(kTest), {gpr(wide, write()), imm(random.below(wide))}); break;
        case 1: op(random.any(kTest), {gpr(wide, write()), gpr(wide, read())}); break;
        case 2: op(random.any(kCount), {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())}); break;
        case 3: op(ZYDIS_MNEMONIC_ANDN, {gpr(size, write()), gpr(size, read()), gpr(size, read())}); break;
        case 4: op(random.any(kLowest), {gpr(size, write()), gpr(size, read())}); break;
        default: op(ZYDIS_MNEMONIC_BEXTR, {gpr(size, write()), gpr(size, read()), gpr(size, read())}); break;
        }
    }

    void with_index() {
        const unsigned n = write(), size = 8u << random.below(4), scale = 1u << random.below(3);
        op(ZYDIS_MNEMONIC_AND, {gpr(32, n), imm(0xF8)});
        const Operand there = mem(size / 8, ZYDIS_REGISTER_RBX, -1024 + int64_t(random.below(32)) * 32, gpr_register(64, n), scale);
        if (random.one_in(2)) op(ZYDIS_MNEMONIC_ADD, {gpr(size, write()), there}); else op(ZYDIS_MNEMONIC_MOV, {there, gpr(size, read())});
    }

    void vector_integers() {
        static constexpr ZydisMnemonic kTwo[] = {ZYDIS_MNEMONIC_PADDB, ZYDIS_MNEMONIC_PADDD, ZYDIS_MNEMONIC_PSUBW, ZYDIS_MNEMONIC_PSUBQ, ZYDIS_MNEMONIC_PAND, ZYDIS_MNEMONIC_PANDN, ZYDIS_MNEMONIC_POR,
            ZYDIS_MNEMONIC_PXOR, ZYDIS_MNEMONIC_PCMPEQB, ZYDIS_MNEMONIC_PCMPGTD, ZYDIS_MNEMONIC_PUNPCKLBW, ZYDIS_MNEMONIC_PUNPCKHDQ, ZYDIS_MNEMONIC_PSHUFB, ZYDIS_MNEMONIC_PMULLD, ZYDIS_MNEMONIC_PMADDWD,
            ZYDIS_MNEMONIC_PACKUSWB, ZYDIS_MNEMONIC_PMINSW, ZYDIS_MNEMONIC_PMAXUB, ZYDIS_MNEMONIC_XORPS, ZYDIS_MNEMONIC_ANDPD, ZYDIS_MNEMONIC_UNPCKLPS, ZYDIS_MNEMONIC_PABSW, ZYDIS_MNEMONIC_MOVDQA,
            ZYDIS_MNEMONIC_MOVUPS, ZYDIS_MNEMONIC_PMOVZXBW, ZYDIS_MNEMONIC_PBLENDVB};
        static constexpr ZydisMnemonic kImmediate[] = {ZYDIS_MNEMONIC_PSHUFD, ZYDIS_MNEMONIC_PSHUFLW, ZYDIS_MNEMONIC_SHUFPS, ZYDIS_MNEMONIC_PALIGNR, ZYDIS_MNEMONIC_PBLENDW};
        static constexpr ZydisMnemonic kShift[] = {ZYDIS_MNEMONIC_PSLLD, ZYDIS_MNEMONIC_PSRLQ, ZYDIS_MNEMONIC_PSRAW, ZYDIS_MNEMONIC_PSLLDQ, ZYDIS_MNEMONIC_PSRLDQ};
        const unsigned to = written_vector(), size = 32u << random.below(2);
        switch (random.below(18)) {
        case 0: case 1: case 2: case 3: case 4: op(random.any(kTwo), {xmm(to), xmm(vector())}); break;
        case 5: op(random.any(kTwo), {xmm(to), memory(16)}); break;
        case 6: op(random.any(kImmediate), {xmm(to), random.one_in(3) ? memory(16) : xmm(vector()), imm(int8_t(random.next()))}); break;
        case 7: op(random.any(kShift), {xmm(to), imm(random.below(20))}); break;
        case 8: op(ZYDIS_MNEMONIC_PXOR, {xmm(to), xmm(to)}); break;
        case 9: op(size == 32 ? ZYDIS_MNEMONIC_MOVD : ZYDIS_MNEMONIC_MOVQ, {xmm(to), gpr(size, read())}); break;
        case 10: op(size == 32 ? ZYDIS_MNEMONIC_MOVD : ZYDIS_MNEMONIC_MOVQ, {gpr(size, write()), xmm(vector())}); break;
        case 11: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVSS : ZYDIS_MNEMONIC_MOVD, {xmm(to), memory(4)}); break;
        case 12: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVSD : ZYDIS_MNEMONIC_MOVQ, {xmm(to), memory(8)}); break;
        case 13: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVHLPS : ZYDIS_MNEMONIC_MOVSS, {xmm(to), xmm(vector())}); break;
        case 14: op(random.one_in(2) ? ZYDIS_MNEMONIC_MOVDQU : ZYDIS_MNEMONIC_MOVAPS, {memory(16), xmm(vector())}); break;
        case 15: op(random.one_in(2) ? ZYDIS_MNEMONIC_PMOVMSKB : ZYDIS_MNEMONIC_MOVMSKPS, {gpr(32, write()), xmm(vector())}); break;
        case 16: if (random.one_in(2)) op(ZYDIS_MNEMONIC_PINSRD, {xmm(to), gpr(32, read()), imm(random.below(4))}); else op(ZYDIS_MNEMONIC_PEXTRQ, {gpr(64, write()), xmm(vector()), imm(random.below(2))}); break;
        default: op(ZYDIS_MNEMONIC_PTEST, {xmm(vector()), xmm(vector())}); defined = kFlagsAll; break;
        }
    }

    void vector_avx() {                      // the upper halves: VEX.128 clears one, 256 bits use them, legacy code beside it leaves them alone
        static constexpr ZydisMnemonic kThree[] = {ZYDIS_MNEMONIC_VPADDD, ZYDIS_MNEMONIC_VPXOR, ZYDIS_MNEMONIC_VPAND, ZYDIS_MNEMONIC_VPCMPEQW, ZYDIS_MNEMONIC_VPUNPCKLDQ, ZYDIS_MNEMONIC_VPSHUFB},
                                       kWide[] = {ZYDIS_MNEMONIC_VXORPS, ZYDIS_MNEMONIC_VANDPD, ZYDIS_MNEMONIC_VORPS, ZYDIS_MNEMONIC_VUNPCKHPS, ZYDIS_MNEMONIC_VUNPCKLPD};
        const unsigned to = written_vector();
        switch (random.below(14)) {
        case 0: case 1: op(random.any(kThree), {xmm(to), xmm(vector()), random.one_in(3) ? memory(16) : xmm(vector())}); break;
        case 2: case 3: op(random.any(kWide), {ymm(to), ymm(vector()), random.one_in(3) ? memory(32) : ymm(vector())}); break;
        case 4: op(ZYDIS_MNEMONIC_VMOVUPS, {ymm(to), memory(32)}); break;
        case 5: op(ZYDIS_MNEMONIC_VMOVUPS, {memory(32), ymm(vector())}); break;
        case 6: op(ZYDIS_MNEMONIC_VMOVDQA, {xmm(to), xmm(vector())}); break;
        case 7: op(ZYDIS_MNEMONIC_VINSERTF128, {ymm(to), ymm(vector()), xmm(vector()), imm(random.below(2))}); break;
        case 8: op(ZYDIS_MNEMONIC_VEXTRACTF128, {xmm(to), ymm(vector()), imm(random.below(2))}); break;
        case 9: op(ZYDIS_MNEMONIC_VPERM2F128, {ymm(to), ymm(vector()), ymm(vector()), imm(int8_t(random.next() & 0xBB))}); break;
        case 10: op(ZYDIS_MNEMONIC_VBROADCASTSS, {ymm(to), memory(4)}); break;
        case 11: op(ZYDIS_MNEMONIC_VMOVSS, {xmm(to), xmm(vector()), xmm(vector())}); break;
        case 12: op(ZYDIS_MNEMONIC_VPTEST, {ymm(vector()), ymm(vector())}); defined = kFlagsAll; break;
        default: if (random.one_in(3)) op(vectors == 0xFFFF && random.one_in(3) ? ZYDIS_MNEMONIC_VZEROALL : ZYDIS_MNEMONIC_VZEROUPPER); break;
        }
    }

    // Arithmetic on numbers that were integers a moment ago: no operand is a NaN, whose bits the compiler may take from either side. `fixed_only`: the integers come from
    // where nothing writes; with another rounding than the usual the compiler must not know them.
    void floats(bool fixed_only) {
        static constexpr ZydisMnemonic kPacked[] = {ZYDIS_MNEMONIC_ADDPS, ZYDIS_MNEMONIC_SUBPS, ZYDIS_MNEMONIC_MULPS, ZYDIS_MNEMONIC_MINPS, ZYDIS_MNEMONIC_MAXPS, ZYDIS_MNEMONIC_ADDSS, ZYDIS_MNEMONIC_MULSS,
            ZYDIS_MNEMONIC_SUBSS, ZYDIS_MNEMONIC_ADDSUBPS, ZYDIS_MNEMONIC_HADDPS}, kDouble[] = {ZYDIS_MNEMONIC_ADDPD, ZYDIS_MNEMONIC_SUBPD, ZYDIS_MNEMONIC_MULPD, ZYDIS_MNEMONIC_ADDSD, ZYDIS_MNEMONIC_MULSD,
            ZYDIS_MNEMONIC_MINSD}, kAvx[] = {ZYDIS_MNEMONIC_VADDPS, ZYDIS_MNEMONIC_VSUBPS, ZYDIS_MNEMONIC_VMULPS, ZYDIS_MNEMONIC_VMAXPS};
        const unsigned one = written_vector(), other = written_vector(), size = 32u << random.below(2);
        const auto integers = [&](unsigned bytes) { return fixed_only ? fixed(bytes) : random.one_in(2) ? memory(bytes) : xmm(vector()); };
        switch (random.below(4)) {
        case 0:
            op(ZYDIS_MNEMONIC_CVTDQ2PS, {xmm(one), integers(16)});
            op(ZYDIS_MNEMONIC_CVTDQ2PS, {xmm(other), integers(16)});
            for (unsigned i = random.below(3) + 1; i != 0; --i) op(random.any(kPacked), {xmm(one), xmm(other)});
            if (random.one_in(2)) op(ZYDIS_MNEMONIC_DIVPS, {xmm(one), at(16, constants)});
            if (random.one_in(4)) { op(ZYDIS_MNEMONIC_MAXPS, {xmm(one), at(16, constants)}); op(ZYDIS_MNEMONIC_SQRTPS, {xmm(one), xmm(one)}); }
            switch (random.below(6)) {
            case 0: op(ZYDIS_MNEMONIC_CVTTPS2DQ, {xmm(other), xmm(one)}); break;
            case 1: op(ZYDIS_MNEMONIC_CVTPS2DQ, {xmm(one), xmm(one)}); break;
            case 2: op(ZYDIS_MNEMONIC_COMISS, {xmm(one), xmm(other)}); defined = kFlagsAll; break;
            case 3: op(ZYDIS_MNEMONIC_CVTSS2SI, {gpr(size, write()), xmm(one)}); break;
            case 4: op(ZYDIS_MNEMONIC_CMPPS, {xmm(one), xmm(other), imm(random.below(8))}); break;
            default: break;
            }
            break;
        case 1:
            op(ZYDIS_MNEMONIC_CVTDQ2PD, {xmm(one), integers(8)});
            if (fixed_only || random.one_in(2)) op(ZYDIS_MNEMONIC_CVTDQ2PD, {xmm(other), integers(8)});
            else { op(ZYDIS_MNEMONIC_PXOR, {xmm(other), xmm(other)}); op(ZYDIS_MNEMONIC_CVTSI2SD, {xmm(other), gpr(size, read())}); }
            for (unsigned i = random.below(4) + 1; i != 0; --i) op(random.any(kDouble), {xmm(one), xmm(other)});
            if (random.one_in(2)) op(ZYDIS_MNEMONIC_CVTTSD2SI, {gpr(size, write()), xmm(one)});
            else if (random.one_in(2)) { op(ZYDIS_MNEMONIC_UCOMISD, {xmm(one), xmm(other)}); defined = kFlagsAll; }
            else op(ZYDIS_MNEMONIC_CVTSD2SS, {xmm(one), xmm(one)});
            break;
        case 2:
            op(ZYDIS_MNEMONIC_VCVTDQ2PS, {ymm(one), fixed_only ? fixed(32) : random.one_in(2) ? memory(32) : ymm(vector())});
            op(ZYDIS_MNEMONIC_VCVTDQ2PS, {ymm(other), fixed_only ? fixed(32) : memory(32)});
            for (unsigned i = random.below(3) + 1; i != 0; --i) op(random.any(kAvx), {ymm(one), ymm(one), ymm(other)});
            if (random.one_in(2)) op(ZYDIS_MNEMONIC_VADDSS, {xmm(other), xmm(one), xmm(one)});
            break;
        default:
            op(ZYDIS_MNEMONIC_XORPS, {xmm(one), xmm(one)});
            op(ZYDIS_MNEMONIC_CVTSI2SS, {xmm(one), fixed_only ? fixed(size / 8) : random.one_in(2) ? memory(size / 8) : gpr(size, read())});
            op(ZYDIS_MNEMONIC_MULSS, {xmm(one), at(4, constants)});
            if (random.one_in(2)) op(ZYDIS_MNEMONIC_ROUNDSS, {xmm(one), xmm(one), imm(random.below(4))});
            break;
        }
    }

    [[noreturn]] static void wrong(const char* what) { std::printf("instruction_maker: %s\n", what); std::exit(3); }

private:
    void account(size_t start) {
        ZydisDecoder decoder;
        ZydisDecodedInstruction info;
        ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
        if (!ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&decoder, nullptr, a.bytes.data() + start, a.bytes.size() - start, &info)) || info.length != a.bytes.size() - start) wrong("something that does not decode");
        ++instructions;
        used[info.mnemonic] = true;
        if (!info.cpu_flags) return;
        if (info.cpu_flags->tested & kFlagsAll & ~defined) wrong(ZydisMnemonicGetString(info.mnemonic));      // it reads flags that nobody defined
        defined = (defined | (info.cpu_flags->modified | info.cpu_flags->set_0 | info.cpu_flags->set_1)) & ~info.cpu_flags->undefined & kFlagsAll;
    }
};

}  // namespace nue::x64test
