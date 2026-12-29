// The instructions that do not go alone, and those whose helpers get the context itself: each group sets up its operands and leaves everything in order behind it.
#pragma once
#include "instruction_maker.hpp"

namespace nue::x64test {

class GroupMaker : public InstructionMaker {
public:
    void group() {
        const size_t start = a.bytes.size();
        do {
            switch (random.below(10)) {
            case 0: division(); break;
            case 1: case 2: strings(); break;
            case 3: x87(); break;
            case 4: mmx(); break;
            case 5: ciphers(); break;
            case 6: by_address(); break;
            case 7: atomics(); break;
            case 8: system(); break;
            default: rounding(); break;
            }
        } while (a.bytes.size() == start);
    }

    void division() {
        if (!may(1u << kAx | 1u << kDx)) return;
        const unsigned size = 32u << random.below(2);
        unsigned by;
        do by = read(); while (by == kAx || by == kDx);
        if (random.one_in(8)) { op(random.one_in(2) ? ZYDIS_MNEMONIC_DIV : ZYDIS_MNEMONIC_IDIV, {gpr(size, by)}); return; }      // more often than not a divide error
        const bool set = may(1u << by);
        if (set) op(ZYDIS_MNEMONIC_OR, {gpr(size, by), imm(1)});
        else op(ZYDIS_MNEMONIC_OR, {mem(size / 8, ZYDIS_REGISTER_RBX, 64), imm(1)});
        op(ZYDIS_MNEMONIC_XOR, {gpr(32, kDx), gpr(32, kDx)});
        op(ZYDIS_MNEMONIC_DIV, {set ? gpr(size, by) : mem(size / 8, ZYDIS_REGISTER_RBX, 64)});
    }

    void strings() {
        if (!may(1u << kSi | 1u << kDi | 1u << kCx)) return;
        const bool down = random.one_in(4), wide = random.one_in(2);
        op(ZYDIS_MNEMONIC_LEA, {gpr(64, kSi), mem(8, ZYDIS_REGISTER_RBX, int64_t(random.below(128)) * 8 - 512)});
        op(ZYDIS_MNEMONIC_LEA, {gpr(64, kDi), mem(8, ZYDIS_REGISTER_RBX, int64_t(random.below(128)) * 8 - 512)});
        op(ZYDIS_MNEMONIC_MOV, {gpr(32, kCx), imm(1 + random.below(20))});
        if (down) op(ZYDIS_MNEMONIC_STD);
        switch (random.below(may(1u << kAx) ? 8 : 6)) {
        case 0: raw({0xF3, 0xA4}); break;                                                   // rep movsb
        case 1: if (wide) raw({0xF3, 0x48, 0xA5}); else raw({0xF3, 0xA5}); break;           // rep movsq, movsd
        case 2: if (wide) raw({0xF3, 0x48, 0xAB}); else raw({0xF3, 0xAA}); break;           // rep stosq, stosb
        case 3: want(kFlagZ); raw({0xF3, 0xA6}); break;                                     // repe cmpsb, which reads the flag as far as the decoder knows
        case 4: want(kFlagZ); raw({0xF2, 0xAE}); break;                                     // repne scasb
        case 5: raw({0xA5}); raw({0x48, 0xA7}); break;                                      // movsd, cmpsq
        case 6: raw({0xAC}); break;                                                         // lodsb
        default: raw({0x48, 0xAD}); raw({0xAB}); break;                                     // lodsq, stosd
        }
        if (down) op(ZYDIS_MNEMONIC_CLD);
    }

    void x87() {
        op(ZYDIS_MNEMONIC_FILD, {memory(8)});
        op(ZYDIS_MNEMONIC_FILD, {memory(4)});
        if (random.one_in(2)) raw({0xD8, 0xC1});                                            // fadd st, st(1)
        if (random.one_in(3)) { raw({0xD9, 0xE8}); raw({0xDE, 0xC1}); }                     // fld1, faddp
        if (random.one_in(2)) { raw({0xDB, 0xF1}); defined = kFlagC | kFlagP | kFlagZ; }    // fcomi st, st(1)
        if (may(1u << kAx) && random.one_in(2)) raw({0xDF, 0xE0});                          // fnstsw ax
        raw({0xDE, 0xC9});                                                                  // fmulp
        op(random.one_in(2) ? ZYDIS_MNEMONIC_FISTP : ZYDIS_MNEMONIC_FSTP, {memory(8)});
    }

    void mmx() {
        const auto mm = [](unsigned n) { return reg(static_cast<ZydisRegister>(ZYDIS_REGISTER_MM0 + n)); };
        const unsigned one = random.below(8), other = random.below(8);
        op(ZYDIS_MNEMONIC_MOVQ, {mm(one), memory(8)});
        op(ZYDIS_MNEMONIC_MOVD, {mm(other), gpr(32, read())});
        op(ZYDIS_MNEMONIC_PADDW, {mm(one), mm(other)});
        if (random.one_in(2)) op(ZYDIS_MNEMONIC_MOVQ2DQ, {xmm(written_vector()), mm(one)});
        if (random.one_in(2)) op(ZYDIS_MNEMONIC_MOVD, {gpr(32, write()), mm(one)});
        op(ZYDIS_MNEMONIC_MOVQ, {memory(8), mm(one)});
        op(ZYDIS_MNEMONIC_EMMS);
    }

    void ciphers() {
        static constexpr ZydisMnemonic kRounds[] = {ZYDIS_MNEMONIC_AESENC, ZYDIS_MNEMONIC_AESENCLAST, ZYDIS_MNEMONIC_AESDEC, ZYDIS_MNEMONIC_AESDECLAST, ZYDIS_MNEMONIC_AESIMC};
        const unsigned to = written_vector();
        const Operand from = random.one_in(3) ? memory(16) : xmm(vector());
        for (unsigned i = random.below(3) + 1; i != 0; --i) op(random.any(kRounds), {xmm(to), from});
        switch (random.below(4)) {
        case 0: op(ZYDIS_MNEMONIC_AESKEYGENASSIST, {xmm(to), from, imm(1)}); break;
        case 1: op(ZYDIS_MNEMONIC_PCLMULQDQ, {xmm(to), from, imm(random.below(2) * 16 + random.below(2))}); break;
        case 2: op(ZYDIS_MNEMONIC_VPCLMULQDQ, {xmm(to), xmm(vector()), from, imm(0)}); break;
        default: op(ZYDIS_MNEMONIC_VAESENC, {xmm(to), xmm(vector()), from}); break;
        }
    }

    // Helpers that take vector registers by address, and the results that come back in registers nobody names.
    void by_address() {
        const unsigned to = written_vector(), size = 32u << random.below(2);
        switch (random.below(8)) {
        case 0:
            if (!may(1u << kDi)) break;
            op(ZYDIS_MNEMONIC_LEA, {gpr(64, kDi), mem(8, ZYDIS_REGISTER_RBX, int64_t(random.below(512)))});
            op(ZYDIS_MNEMONIC_MASKMOVDQU, {xmm(vector()), xmm(vector())});
            break;
        case 1: op(ZYDIS_MNEMONIC_VMASKMOVPS, {ymm(to), ymm(vector()), memory(32)}); break;
        case 2: op(ZYDIS_MNEMONIC_VMASKMOVPS, {memory(16), xmm(vector()), xmm(vector())}); break;
        case 3: case 4:
            if (!may(1u << kCx)) break;
            op(ZYDIS_MNEMONIC_PCMPISTRI, {xmm(vector()), random.one_in(2) ? memory(16) : xmm(vector()), imm(random.below(64))});
            defined = kFlagsAll;
            break;
        case 5: if (vectors & 1) { op(ZYDIS_MNEMONIC_PCMPESTRM, {xmm(vector()), xmm(vector()), imm(random.below(128))}); defined = kFlagsAll; } break;
        case 6: op(ZYDIS_MNEMONIC_CRC32, {gpr(size, write()), random.one_in(2) ? gpr(8, read()) : memory(size / 8)}); break;
        default: op(ZYDIS_MNEMONIC_EXTRQ, {xmm(to), xmm(vector())}); break;
        }
    }

    void atomics() {
        static constexpr ZydisMnemonic kLocked[] = {ZYDIS_MNEMONIC_ADD, ZYDIS_MNEMONIC_XOR, ZYDIS_MNEMONIC_OR, ZYDIS_MNEMONIC_SUB};
        const unsigned size = 8u << random.below(4);
        switch (random.below(6)) {
        case 0: op(random.any(kLocked), {memory(size / 8), gpr(size, read())}, ZYDIS_ATTRIB_HAS_LOCK); break;
        case 1: op(ZYDIS_MNEMONIC_XADD, {memory(size / 8), gpr(size, write())}, ZYDIS_ATTRIB_HAS_LOCK); break;
        case 2: if (may(1u << kAx)) op(ZYDIS_MNEMONIC_CMPXCHG, {memory(size / 8), gpr(size, read())}, ZYDIS_ATTRIB_HAS_LOCK); break;
        case 3: op(ZYDIS_MNEMONIC_XCHG, {memory(size / 8), gpr(size, write())}); break;
        case 4: if (may(1u << kAx | 1u << kDx)) op(ZYDIS_MNEMONIC_CMPXCHG16B, {memory(16)}, ZYDIS_ATTRIB_HAS_LOCK); break;
        default: op(random.one_in(2) ? ZYDIS_MNEMONIC_MFENCE : ZYDIS_MNEMONIC_LFENCE); break;
        }
    }

    void system() {
        const uint32_t all = 1u << kAx | 1u << kCx | 1u << kDx;
        switch (random.below(7)) {
        case 0:
            if (!may(all)) break;
            op(ZYDIS_MNEMONIC_PUSH, {gpr(64, kBx)});                                        // cpuid writes it, and the block is there
            op(ZYDIS_MNEMONIC_MOV, {gpr(32, kAx), imm(random.one_in(2) ? 1 : 0)});
            op(ZYDIS_MNEMONIC_CPUID);
            op(ZYDIS_MNEMONIC_MOV, {gpr(32, kCx), gpr(32, kBx)});
            op(ZYDIS_MNEMONIC_POP, {gpr(64, kBx)});
            break;
        case 1: if (may(1u << kAx | 1u << kDx)) op(ZYDIS_MNEMONIC_RDTSC); break;
        case 2: op(ZYDIS_MNEMONIC_STMXCSR, {memory(4)}); break;
        case 3: op(ZYDIS_MNEMONIC_PAUSE); break;
        case 4: case 5: {                                                                   // every vector register over other work, which may then write them all
            const uint32_t before = vectors;
            op(ZYDIS_MNEMONIC_FXSAVE, {mem(512, ZYDIS_REGISTER_RBX, kSaved)});
            vectors = 0xFFFF;
            for (unsigned i = random.below(4) + 1; i != 0; --i) vector_integers();
            vectors = before;
            op(ZYDIS_MNEMONIC_FXRSTOR, {mem(512, ZYDIS_REGISTER_RBX, kSaved)});
            break;
        }
        default:                                                                            // the carry is the answer; the others have no value to rely on
            if (system_v && may(all | 1u << 11)) { op(ZYDIS_MNEMONIC_SYSCALL); defined = kFlagC; }
            break;
        }
    }

    // Another rounding for a while. What is calculated before, in between and after must stay there.
    void rounding() {
        floats(true);
        set_mode(1 + random.below(3));
        for (unsigned i = random.below(3) + 1; i != 0; --i) floats(true);
        set_mode(0);
        floats(true);
    }
    void set_mode(unsigned n) { op(ZYDIS_MNEMONIC_LDMXCSR, {mem(4, ZYDIS_REGISTER_RBX, kModes + 4 * int64_t(n))}); }
};

}  // namespace nue::x64test
