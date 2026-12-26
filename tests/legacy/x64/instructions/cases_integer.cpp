// The integer family (src/legacy/x64/recomp/emit_integer.cpp), and push, pop, pushfq and popfq of the control family.
#include "cases.hpp"

namespace nue::x64test {

void add_cases(Cases& c) {
    const Operand ah = reg(ZYDIS_REGISTER_AH), ch = reg(ZYDIS_REGISTER_CH), dh = reg(ZYDIS_REGISTER_DH), bpl = reg(ZYDIS_REGISTER_BPL);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADD, ZYDIS_MNEMONIC_ADC, ZYDIS_MNEMONIC_SUB, ZYDIS_MNEMONIC_SBB, ZYDIS_MNEMONIC_AND, ZYDIS_MNEMONIC_OR, ZYDIS_MNEMONIC_XOR, ZYDIS_MNEMONIC_CMP,
                                  ZYDIS_MNEMONIC_TEST}) {
        for (const unsigned bits : {8u, 16u, 32u, 64u}) {
            c.add(m, {gpr(bits, 0), gpr(bits, 1)});
            c.add(m, {gpr(bits, 9), gpr(bits, 5)});
            c.add(m, {data(bits / 8), gpr(bits, 2)});
            c.add(m, {data_indexed(bits / 8, 4), gpr(bits, 13)});
            if (m != ZYDIS_MNEMONIC_TEST) c.add(m, {gpr(bits, 2), data(bits / 8)});
            c.add(m, {gpr(bits, 1), imm(0x35)});
            c.add(m, {gpr(bits, 0), imm(-7)});
            c.add(m, {data(bits / 8), imm(-1)});
        }
        c.add(m, {ah, dh});
        c.add(m, {ch, gpr(8, 0)});
        c.add(m, {bpl, gpr(8, 11)});
        c.add(m, {gpr(64, 8), imm(0x12345678)});
        c.add(m, {gpr(32, 8), imm(int64_t(0xFFFFFFFF80000000))});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_INC, ZYDIS_MNEMONIC_DEC, ZYDIS_MNEMONIC_NEG, ZYDIS_MNEMONIC_NOT, ZYDIS_MNEMONIC_MUL, ZYDIS_MNEMONIC_IMUL, ZYDIS_MNEMONIC_DIV, ZYDIS_MNEMONIC_IDIV}) {
        for (const unsigned bits : {8u, 16u, 32u, 64u}) { c.add(m, {gpr(bits, 1)}); c.add(m, {gpr(bits, 10)}); c.add(m, {data(bits / 8)}); }
        c.add(m, {ch});
    }
    for (const unsigned bits : {16u, 32u, 64u}) {
        c.add(ZYDIS_MNEMONIC_IMUL, {gpr(bits, 0), gpr(bits, 1)});
        c.add(ZYDIS_MNEMONIC_IMUL, {gpr(bits, 14), data(bits / 8)});
        c.add(ZYDIS_MNEMONIC_IMUL, {gpr(bits, 2), gpr(bits, 1), imm(-3)});
        c.add(ZYDIS_MNEMONIC_IMUL, {gpr(bits, 2), data(bits / 8), imm(0x1234)});
        c.add(ZYDIS_MNEMONIC_MOVZX, {gpr(bits, 0), gpr(8, 1)});
        c.add(ZYDIS_MNEMONIC_MOVSX, {gpr(bits, 0), gpr(8, 1)});
        c.add(ZYDIS_MNEMONIC_MOVZX, {gpr(bits, 8), data(1)});
        c.add(ZYDIS_MNEMONIC_MOVSX, {gpr(bits, 8), data(1)});
        c.add(ZYDIS_MNEMONIC_LEA, {gpr(bits, 0), mem(8, ZYDIS_REGISTER_RCX, -0x20, ZYDIS_REGISTER_RDX, 8)});
        c.add(ZYDIS_MNEMONIC_MOVBE, {gpr(bits, 0), data(bits / 8)});
        c.add(ZYDIS_MNEMONIC_MOVBE, {data(bits / 8), gpr(bits, 0)});
        if (bits > 16) {
            c.add(ZYDIS_MNEMONIC_MOVZX, {gpr(bits, 0), gpr(16, 1)});
            c.add(ZYDIS_MNEMONIC_MOVSX, {gpr(bits, 0), data(2)});
            c.add(ZYDIS_MNEMONIC_BSWAP, {gpr(bits, 9)});
            c.add(ZYDIS_MNEMONIC_MOVNTI, {data(bits / 8), gpr(bits, 1)});
        }
        for (int cc = 0; cc < 16; ++cc) {
            static constexpr ZydisMnemonic kMoves[16] = {ZYDIS_MNEMONIC_CMOVO, ZYDIS_MNEMONIC_CMOVNO, ZYDIS_MNEMONIC_CMOVB, ZYDIS_MNEMONIC_CMOVNB, ZYDIS_MNEMONIC_CMOVZ, ZYDIS_MNEMONIC_CMOVNZ,
                ZYDIS_MNEMONIC_CMOVBE, ZYDIS_MNEMONIC_CMOVNBE, ZYDIS_MNEMONIC_CMOVS, ZYDIS_MNEMONIC_CMOVNS, ZYDIS_MNEMONIC_CMOVP, ZYDIS_MNEMONIC_CMOVNP, ZYDIS_MNEMONIC_CMOVL,
                ZYDIS_MNEMONIC_CMOVNL, ZYDIS_MNEMONIC_CMOVLE, ZYDIS_MNEMONIC_CMOVNLE};
            c.add(kMoves[cc], {gpr(bits, 0), gpr(bits, 1)});
            c.add(kMoves[cc], {gpr(bits, 11), data(bits / 8)});
        }
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_SETO, ZYDIS_MNEMONIC_SETNO, ZYDIS_MNEMONIC_SETB, ZYDIS_MNEMONIC_SETNB, ZYDIS_MNEMONIC_SETZ, ZYDIS_MNEMONIC_SETNZ, ZYDIS_MNEMONIC_SETBE,
                                  ZYDIS_MNEMONIC_SETNBE, ZYDIS_MNEMONIC_SETS, ZYDIS_MNEMONIC_SETNS, ZYDIS_MNEMONIC_SETP, ZYDIS_MNEMONIC_SETNP, ZYDIS_MNEMONIC_SETL, ZYDIS_MNEMONIC_SETNL,
                                  ZYDIS_MNEMONIC_SETLE, ZYDIS_MNEMONIC_SETNLE}) {
        c.add(m, {gpr(8, 0)});
        c.add(m, {data(1)});
    }
    for (const unsigned bits : {8u, 16u, 32u, 64u}) {
        c.add(ZYDIS_MNEMONIC_MOV, {gpr(bits, 0), gpr(bits, 1)});
        c.add(ZYDIS_MNEMONIC_MOV, {gpr(bits, 15), data(bits / 8)});
        c.add(ZYDIS_MNEMONIC_MOV, {data_indexed(bits / 8, 8), gpr(bits, 1)});
        c.add(ZYDIS_MNEMONIC_MOV, {gpr(bits, 2), imm(-2)});
        c.add(ZYDIS_MNEMONIC_MOV, {data(bits / 8), imm(0x11)});
        c.add(ZYDIS_MNEMONIC_XCHG, {gpr(bits, 1), gpr(bits, 9)});
    }
    c.add(ZYDIS_MNEMONIC_MOV, {gpr(64, 1), imm(0x123456789ABCDEF0)});
    c.add(ZYDIS_MNEMONIC_MOV, {dh, ah});
    c.add(ZYDIS_MNEMONIC_MOVZX, {gpr(32, 0), ch});
    c.add(ZYDIS_MNEMONIC_MOVSX, {gpr(32, 0), ah});
    c.add(ZYDIS_MNEMONIC_MOVSXD, {gpr(64, 0), gpr(32, 1)});
    c.add(ZYDIS_MNEMONIC_MOVSXD, {gpr(64, 8), data(4)});
    c.bytes({0x67, 0x42, 0x8D, 0x44, 0x49, 0x05});     // lea eax, [ecx+r9d*2+5]: the sum wraps at 32 bits
    c.bytes({0x67, 0x4A, 0x8D, 0x44, 0x49, 0x05});     // lea rax, [ecx+r9d*2+5]
    c.bytes({0x87, 0xC0});                             // xchg eax, eax: not a nop, it clears the upper half
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CBW, ZYDIS_MNEMONIC_CWDE, ZYDIS_MNEMONIC_CDQE, ZYDIS_MNEMONIC_CWD, ZYDIS_MNEMONIC_CDQ, ZYDIS_MNEMONIC_CQO, ZYDIS_MNEMONIC_LAHF, ZYDIS_MNEMONIC_SAHF,
                                  ZYDIS_MNEMONIC_CLC, ZYDIS_MNEMONIC_STC, ZYDIS_MNEMONIC_CMC, ZYDIS_MNEMONIC_XLAT})
        c.add(m, {});
    c.add(ZYDIS_MNEMONIC_PUSH, {gpr(64, 1)});
    c.add(ZYDIS_MNEMONIC_PUSH, {gpr(64, 4)});
    c.add(ZYDIS_MNEMONIC_PUSH, {data(8)});
    c.add(ZYDIS_MNEMONIC_PUSH, {imm(-5)});
    c.add(ZYDIS_MNEMONIC_POP, {gpr(64, 9)});
    c.add(ZYDIS_MNEMONIC_POP, {data(8)});
    c.add(ZYDIS_MNEMONIC_POP, {mem(8, ZYDIS_REGISTER_RSP, 0x20)});
}

}  // namespace nue::x64test
