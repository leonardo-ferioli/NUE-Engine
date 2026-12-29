// Random straight code for make_sequences.cpp: one instruction after the other, any of the ones that generated functions treat differently, with operands that keep
// the program inside its own memory (guest_block.hpp).
//
// The manuals leave some flags undefined after some instructions, and a translation may leave there what it likes. `defined` says which ones have a value; an
// instruction that reads another flag gets a comparison in front, and one that slips through ends the program.
#pragma once
#include "guest_block.hpp"
#include "support/assembler.hpp"

#define OP(name) ZYDIS_MNEMONIC_##name       // the generator's files are full of them

namespace nue::x64test {

enum : uint32_t {
    kFlagC = 1u << 0, kFlagP = 1u << 2, kFlagA = 1u << 4, kFlagZ = 1u << 6, kFlagS = 1u << 7, kFlagO = 1u << 11,
    kFlagsAll = kFlagC | kFlagP | kFlagA | kFlagZ | kFlagS | kFlagO
};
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
        if (flags & ~defined) op(OP(CMP), {gpr(32, read()), gpr(32, read())});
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
        static constexpr ZydisMnemonic kAll[] = {OP(ADD), OP(SUB), OP(AND), OP(OR), OP(XOR), OP(CMP), OP(TEST),
                                                 OP(ADC), OP(SBB), OP(IMUL), OP(XADD), OP(CMPXCHG)};
        const ZydisMnemonic m = random.any(kAll);
        const unsigned size = 8u << random.below(4);
        if (m == OP(ADC) || m == OP(SBB)) want(kFlagC);
        if (random.one_in(10)) { const unsigned n = write(); op(m == OP(XOR) || m == OP(SUB) || m == OP(SBB) ? m : OP(XOR), {gpr(32, n), gpr(32, n)}); return; }
        if (m == OP(IMUL)) {
            const unsigned wide = 16u << random.below(3);
            if (random.one_in(2)) op(m, {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())});
            else op(m, {gpr(wide, write()), gpr(wide, read()), imm(int8_t(random.next()))});
            return;
        }
        if (m == OP(XADD)) { op(m, {gpr(size, write()), gpr(size, write())}); return; }
        if (m == OP(CMPXCHG)) { if (may(1u << kAx)) op(m, {random.one_in(2) ? memory(size / 8) : gpr(size, write()), gpr(size, read())}); return; }
        const bool small = size == 8 || (size != 16 && random.one_in(2));
        const int64_t number = small ? int8_t(random.next()) : size == 16 ? int16_t(random.next()) : int32_t(random.next());
        switch (random.below(6)) {
        case 0: case 1: op(m, {gpr(size, write()), gpr(size, read())}); break;
        case 2: op(m, {gpr(size, write()), memory(size / 8)}); break;                       // not for test
        case 3: op(m, {memory(size / 8), gpr(size, read())}); break;
        case 4: op(m, {gpr(size, write()), imm(number)}); break;
        default: op(m, {memory(size / 8), imm(number)}); break;
        }
    }

    void move() {
        static constexpr ZydisMnemonic kSet[16] = {OP(SETO), OP(SETNO), OP(SETB), OP(SETNB), OP(SETZ), OP(SETNZ), OP(SETBE),
            OP(SETNBE), OP(SETS), OP(SETNS), OP(SETP), OP(SETNP), OP(SETL), OP(SETNL), OP(SETLE), OP(SETNLE)};
        static constexpr ZydisMnemonic kMoveIf[16] = {OP(CMOVO), OP(CMOVNO), OP(CMOVB), OP(CMOVNB), OP(CMOVZ), OP(CMOVNZ),
            OP(CMOVBE), OP(CMOVNBE), OP(CMOVS), OP(CMOVNS), OP(CMOVP), OP(CMOVNP), OP(CMOVL), OP(CMOVNL),
            OP(CMOVLE), OP(CMOVNLE)};
        static constexpr ZydisRegister kHigh[] = {ZYDIS_REGISTER_AH, ZYDIS_REGISTER_CH, ZYDIS_REGISTER_DH};
        const unsigned size = 8u << random.below(4), wide = 16u << random.below(3), c = random.below(16);
        const ZydisRegister base = gpr_register(64, read()), index = gpr_register(64, read());
        switch (random.below(16)) {
        case 0: op(OP(MOV), {gpr(size, write()), gpr(size, read())}); break;
        case 1: op(OP(MOV), {gpr(size, write()), memory(size / 8)}); break;
        case 2: op(OP(MOV), {memory(size / 8), gpr(size, read())}); break;
        case 3: op(OP(MOV), {gpr(wide, write()), imm(int16_t(random.next()))}); break;
        case 4: op(random.one_in(2) ? OP(MOVZX) : OP(MOVSX), {gpr(wide, write()), random.one_in(2) ? gpr(8, read()) : memory(1)}); break;
        case 5: op(random.one_in(2) ? OP(MOVZX) : OP(MOVSX), {gpr(wide, write()), random.one_in(2) ? gpr(16, read()) : memory(2)}); break;
        case 6: op(OP(MOVSXD), {gpr(64, write()), random.one_in(2) ? gpr(32, read()) : memory(4)}); break;
        case 7: case 8: op(OP(LEA), {gpr(32u << random.below(2), write()), mem(8, base, int8_t(random.next()), index, 1u << random.below(4))}); break;
        case 9: op(OP(XCHG), {gpr(size, write()), gpr(size, write())}); break;
        case 10: op(OP(BSWAP), {gpr(32u << random.below(2), write())}); break;
        case 11: want(kConditionReads[c / 2]); op(kSet[c], {random.one_in(4) ? memory(1) : gpr(8, write())}); break;
        case 12: want(kConditionReads[c / 2]); op(kMoveIf[c], {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())}); break;
        case 13: {
            const unsigned to = random.below(3);
            if (may(1u << to)) op(OP(MOV), {reg(kHigh[to]), random.one_in(2) ? reg(kHigh[random.below(3)]) : memory(1)});
            break;
        }
        case 14: op(OP(MOVBE), {gpr(wide, write()), memory(wide / 8)}); break;
        default:                             // over the stack, with something between
            op(OP(PUSH), {gpr(64, read())});
            if (random.one_in(2)) arithmetic();
            op(OP(POP), {gpr(64, write())});
            break;
        }
    }

    void one_operand() {
        static constexpr ZydisMnemonic kOne[] = {OP(INC), OP(DEC), OP(NEG), OP(NOT)};
        static constexpr ZydisMnemonic kExtend[] = {OP(CBW), OP(CWDE), OP(CDQE), OP(CWD), OP(CDQ), OP(CQO)};
        const unsigned size = 8u << random.below(4);
        const bool ax = may(1u << kAx), pair = may(1u << kAx | 1u << kDx);
        switch (random.below(12)) {
        case 0: case 1: case 2: op(random.any(kOne), {gpr(size, write())}); break;
        case 3: op(random.any(kOne), {memory(size / 8)}); break;
        case 4: if (pair) op(random.one_in(2) ? OP(MUL) : OP(IMUL), {gpr(size, read())}); break;
        case 5: if (pair) op(random.any(kExtend)); break;
        case 6: op(OP(STC)); break;
        case 7: want(kFlagC); op(random.one_in(2) ? OP(CMC) : OP(CLC)); break;
        case 8: if (ax) { want(kFlagsAll); op(OP(LAHF)); } break;
        case 9: op(OP(SAHF)); break;
        default:                             // all of them, kept over something that writes others
            if (random.one_in(3)) break;
            want(kFlagsAll);
            op(OP(PUSHFQ));
            arithmetic();
            op(OP(POPFQ));
            defined = kFlagsAll;
            break;
        }
    }

    // What a count does to the flags is not in Zydis's tables: nothing at all when it is 0, and only by 1 the overflow means something.
    void shift() {
        static constexpr ZydisMnemonic kShift[] = {OP(SHL), OP(SHR), OP(SAR)}, kRotate[] = {OP(ROL), OP(ROR)},
                                       kThrough[] = {OP(RCL), OP(RCR)}, kDouble[] = {OP(SHLD), OP(SHRD)};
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
        default:
            op(random.any(kDouble), {gpr(wide, write()), gpr(wide, read()), imm(1 + random.below(wide - 1))});
            after = (after & ~(kFlagO | kFlagA)) | results;
            break;
        }
        if (a.bytes.size() != start) defined = after;
    }

    void bits() {
        static constexpr ZydisMnemonic kTest[] = {OP(BT), OP(BTS), OP(BTR), OP(BTC)},
                                       kCount[] = {OP(POPCNT), OP(LZCNT), OP(TZCNT), OP(BSF), OP(BSR)},
                                       kLowest[] = {OP(BLSI), OP(BLSR), OP(BLSMSK)};
        const unsigned wide = 16u << random.below(3), size = 32u << random.below(2);
        switch (random.below(6)) {
        case 0: op(random.any(kTest), {gpr(wide, write()), imm(random.below(wide))}); break;
        case 1: op(random.any(kTest), {gpr(wide, write()), gpr(wide, read())}); break;
        case 2: op(random.any(kCount), {gpr(wide, write()), random.one_in(3) ? memory(wide / 8) : gpr(wide, read())}); break;
        case 3: op(OP(ANDN), {gpr(size, write()), gpr(size, read()), gpr(size, read())}); break;
        case 4: op(random.any(kLowest), {gpr(size, write()), gpr(size, read())}); break;
        default: op(OP(BEXTR), {gpr(size, write()), gpr(size, read()), gpr(size, read())}); break;
        }
    }

    void with_index() {
        const unsigned n = write(), size = 8u << random.below(4), scale = 1u << random.below(3);
        op(OP(AND), {gpr(32, n), imm(0xF8)});
        const Operand there = mem(size / 8, ZYDIS_REGISTER_RBX, -1024 + int64_t(random.below(32)) * 32, gpr_register(64, n), scale);
        if (random.one_in(2)) op(OP(ADD), {gpr(size, write()), there}); else op(OP(MOV), {there, gpr(size, read())});
    }

    void vector_integers() {
        static constexpr ZydisMnemonic kTwo[] = {OP(PADDB), OP(PADDD), OP(PSUBW), OP(PSUBQ), OP(PAND), OP(PANDN), OP(POR),
            OP(PXOR), OP(PCMPEQB), OP(PCMPGTD), OP(PUNPCKLBW), OP(PUNPCKHDQ), OP(PSHUFB), OP(PMULLD), OP(PMADDWD),
            OP(PACKUSWB), OP(PMINSW), OP(PMAXUB), OP(XORPS), OP(ANDPD), OP(UNPCKLPS), OP(PABSW), OP(MOVDQA),
            OP(MOVUPS), OP(PMOVZXBW), OP(PBLENDVB)};
        static constexpr ZydisMnemonic kImmediate[] = {OP(PSHUFD), OP(PSHUFLW), OP(SHUFPS), OP(PALIGNR), OP(PBLENDW)};
        static constexpr ZydisMnemonic kShift[] = {OP(PSLLD), OP(PSRLQ), OP(PSRAW), OP(PSLLDQ), OP(PSRLDQ)};
        const unsigned to = written_vector(), size = 32u << random.below(2);
        switch (random.below(18)) {
        case 0: case 1: case 2: case 3: case 4: op(random.any(kTwo), {xmm(to), xmm(vector())}); break;
        case 5: op(random.any(kTwo), {xmm(to), memory(16)}); break;
        case 6: op(random.any(kImmediate), {xmm(to), random.one_in(3) ? memory(16) : xmm(vector()), imm(random.below(256))}); break;
        case 7: op(random.any(kShift), {xmm(to), imm(random.below(20))}); break;
        case 8: op(OP(PXOR), {xmm(to), xmm(to)}); break;
        case 9: op(size == 32 ? OP(MOVD) : OP(MOVQ), {xmm(to), gpr(size, read())}); break;
        case 10: op(size == 32 ? OP(MOVD) : OP(MOVQ), {gpr(size, write()), xmm(vector())}); break;
        case 11: op(random.one_in(2) ? OP(MOVSS) : OP(MOVD), {xmm(to), memory(4)}); break;
        case 12: op(random.one_in(2) ? OP(MOVSD) : OP(MOVQ), {xmm(to), memory(8)}); break;
        case 13: op(random.one_in(2) ? OP(MOVHLPS) : OP(MOVSS), {xmm(to), xmm(vector())}); break;
        case 14: op(random.one_in(2) ? OP(MOVDQU) : OP(MOVAPS), {memory(16), xmm(vector())}); break;
        case 15: op(random.one_in(2) ? OP(PMOVMSKB) : OP(MOVMSKPS), {gpr(32, write()), xmm(vector())}); break;
        case 16:
            if (random.one_in(2)) op(OP(PINSRD), {xmm(to), gpr(32, read()), imm(random.below(4))});
            else op(OP(PEXTRQ), {gpr(64, write()), xmm(vector()), imm(random.below(2))});
            break;
        default: op(OP(PTEST), {xmm(vector()), xmm(vector())}); defined = kFlagsAll; break;
        }
    }

    void vector_avx() {                      // the upper halves: VEX.128 clears one, 256 bits use them, legacy code beside it leaves them alone
        static constexpr ZydisMnemonic kThree[] = {OP(VPADDD), OP(VPXOR), OP(VPAND), OP(VPCMPEQW), OP(VPUNPCKLDQ), OP(VPSHUFB)},
                                       kWide[] = {OP(VXORPS), OP(VANDPD), OP(VORPS), OP(VUNPCKHPS), OP(VUNPCKLPD)};
        const unsigned to = written_vector();
        switch (random.below(14)) {
        case 0: case 1: op(random.any(kThree), {xmm(to), xmm(vector()), random.one_in(3) ? memory(16) : xmm(vector())}); break;
        case 2: case 3: op(random.any(kWide), {ymm(to), ymm(vector()), random.one_in(3) ? memory(32) : ymm(vector())}); break;
        case 4: op(OP(VMOVUPS), {ymm(to), memory(32)}); break;
        case 5: op(OP(VMOVUPS), {memory(32), ymm(vector())}); break;
        case 6: op(OP(VMOVDQA), {xmm(to), xmm(vector())}); break;
        case 7: op(OP(VINSERTF128), {ymm(to), ymm(vector()), xmm(vector()), imm(random.below(2))}); break;
        case 8: op(OP(VEXTRACTF128), {xmm(to), ymm(vector()), imm(random.below(2))}); break;
        case 9: op(OP(VPERM2F128), {ymm(to), ymm(vector()), ymm(vector()), imm(random.below(256) & 0xBB)}); break;
        case 10: op(OP(VBROADCASTSS), {ymm(to), memory(4)}); break;
        case 11: op(OP(VMOVSS), {xmm(to), xmm(vector()), xmm(vector())}); break;
        case 12: op(OP(VPTEST), {ymm(vector()), ymm(vector())}); defined = kFlagsAll; break;
        default: if (random.one_in(3)) op(vectors == 0xFFFF && random.one_in(3) ? OP(VZEROALL) : OP(VZEROUPPER)); break;
        }
    }

    // Arithmetic on numbers that were integers a moment ago: no operand is a NaN, whose bits the compiler may take from either side. `fixed_only`: the integers come
    // from where nothing writes; with another rounding than the usual the compiler must not know them.
    void floats(bool fixed_only) {
        static constexpr ZydisMnemonic kPacked[] = {OP(ADDPS), OP(SUBPS), OP(MULPS), OP(MINPS), OP(MAXPS), OP(ADDSS), OP(MULSS),
            OP(SUBSS), OP(ADDSUBPS), OP(HADDPS)}, kDouble[] = {OP(ADDPD), OP(SUBPD), OP(MULPD), OP(ADDSD), OP(MULSD),
            OP(MINSD)}, kAvx[] = {OP(VADDPS), OP(VSUBPS), OP(VMULPS), OP(VMAXPS)};
        const unsigned one = written_vector(), other = written_vector(), size = 32u << random.below(2);
        const auto integers = [&](unsigned bytes) { return fixed_only ? fixed(bytes) : random.one_in(2) ? memory(bytes) : xmm(vector()); };
        switch (random.below(4)) {
        case 0:
            op(OP(CVTDQ2PS), {xmm(one), integers(16)});
            op(OP(CVTDQ2PS), {xmm(other), integers(16)});
            for (unsigned i = random.below(3) + 1; i != 0; --i) op(random.any(kPacked), {xmm(one), xmm(other)});
            if (random.one_in(2)) op(OP(DIVPS), {xmm(one), at(16, constants)});
            if (random.one_in(4)) { op(OP(MAXPS), {xmm(one), at(16, constants)}); op(OP(SQRTPS), {xmm(one), xmm(one)}); }
            switch (random.below(6)) {
            case 0: op(OP(CVTTPS2DQ), {xmm(other), xmm(one)}); break;
            case 1: op(OP(CVTPS2DQ), {xmm(one), xmm(one)}); break;
            case 2: op(OP(COMISS), {xmm(one), xmm(other)}); defined = kFlagsAll; break;
            case 3: op(OP(CVTSS2SI), {gpr(size, write()), xmm(one)}); break;
            case 4: op(OP(CMPPS), {xmm(one), xmm(other), imm(random.below(8))}); break;
            default: break;
            }
            break;
        case 1:
            op(OP(CVTDQ2PD), {xmm(one), integers(8)});
            if (fixed_only || random.one_in(2)) op(OP(CVTDQ2PD), {xmm(other), integers(8)});
            else { op(OP(PXOR), {xmm(other), xmm(other)}); op(OP(CVTSI2SD), {xmm(other), gpr(size, read())}); }
            for (unsigned i = random.below(4) + 1; i != 0; --i) op(random.any(kDouble), {xmm(one), xmm(other)});
            if (random.one_in(2)) op(OP(CVTTSD2SI), {gpr(size, write()), xmm(one)});
            else if (random.one_in(2)) { op(OP(UCOMISD), {xmm(one), xmm(other)}); defined = kFlagsAll; }
            else op(OP(CVTSD2SS), {xmm(one), xmm(one)});
            break;
        case 2:
            op(OP(VCVTDQ2PS), {ymm(one), fixed_only ? fixed(32) : random.one_in(2) ? memory(32) : ymm(vector())});
            op(OP(VCVTDQ2PS), {ymm(other), fixed_only ? fixed(32) : memory(32)});
            for (unsigned i = random.below(3) + 1; i != 0; --i) op(random.any(kAvx), {ymm(one), ymm(one), ymm(other)});
            if (random.one_in(2)) op(OP(VADDSS), {xmm(other), xmm(one), xmm(one)});
            break;
        default:
            op(OP(XORPS), {xmm(one), xmm(one)});
            op(OP(CVTSI2SS), {xmm(one), fixed_only ? fixed(size / 8) : random.one_in(2) ? memory(size / 8) : gpr(size, read())});
            op(OP(MULSS), {xmm(one), at(4, constants)});
            if (random.one_in(2)) op(OP(ROUNDSS), {xmm(one), xmm(one), imm(random.below(4))});
            break;
        }
    }

    [[noreturn]] static void wrong(const char* what) { std::printf("instruction_maker: %s\n", what); std::exit(3); }

private:
    void account(size_t start) {
        ZydisDecoder decoder;
        ZydisDecodedInstruction info;
        ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
        const size_t length = a.bytes.size() - start;
        const bool good = ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&decoder, nullptr, a.bytes.data() + start, length, &info));
        if (!good || info.length != length) wrong("something that does not decode");
        ++instructions;
        used[info.mnemonic] = true;
        if (!info.cpu_flags) return;
        if (info.cpu_flags->tested & kFlagsAll & ~defined) wrong(ZydisMnemonicGetString(info.mnemonic));      // it reads flags that nobody defined
        defined = (defined | (info.cpu_flags->modified | info.cpu_flags->set_0 | info.cpu_flags->set_1)) & ~info.cpu_flags->undefined & kFlagsAll;
    }
};

}  // namespace nue::x64test
