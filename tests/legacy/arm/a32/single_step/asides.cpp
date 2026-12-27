// The cases that say nothing about recompiled code. make_cases.py has the same conditions, to choose by: over all 2,250,000 cases they are exactly those that are wrong, or
// that the decoder refuses.
#include "a32/single_step/cases.hpp"

namespace single_step {
namespace {

enum Row : uint32_t {
    MrsPc, MultiplyPc, StmAtPc, TransferMovesPc, SwpAtPc, UndefinedBranch,
    MsrToThumb, Fields, ShiftByPc, NoRegisters, LdmAtPc, HalfwordMovesPc, PcIsNoByte, PcAsOffset, UserHalfword, OneRegister, SwpOfPc, MsrOfPc, MsrOfNothing, ComparePc, AddPcPc, BxPc, kRows
};
constexpr Aside kAsides[kRows] = {
    // ---- the first six are what ares leaves out of the same data (tests/arm7tdmi/arm7tdmi.cpp, commit 620acad, ISC): the generator had errors there
    {"mrs into pc", true, "the recorded processor does not go where the value says"},
    {"a multiplication with pc", true, "pc is written as a result, and reads 4 too far as an operand; no program does this, and the decoder refuses it"},
    {"stm at pc that moves pc", true, "pc is the base and does not move on the processor; the decoder refuses it"},
    {"ldr or str that moves pc as its base", true, "the base reads 4 too far"},
    {"swp at pc", true, "the address reads 4 too far"},
    {"a Thumb branch with the condition `always`", true, "recorded as a branch. It is the undefined instruction, and games stop on purpose with it"},
    // ---- what the processor does and NUE does not. src/legacy/arm/a32/decode/README.md says why each is refused
    {"msr that sets the bit for Thumb", false, "the instruction behind it was fetched in the other state: only bx changes it"},
    {"a field that must be zero", false, "the ARM7 ignores rd of a comparison, rn of a move, the upper half of a register offset and the low bits of bx; later processors use them"},
    {"a shift by pc", false, "refused by the decoder"},
    {"a block of no registers", false, "the ARM7 moves pc and 64 bytes: refused by the decoder, and a32/roms shows how a console can do it"},
    {"ldm at pc", false, "refused by the decoder"},
    {"a halfword transfer that moves pc as its base", false, "refused by the decoder"},
    {"pc as a byte, as a halfword or as user mode", false, "refused by the decoder"},
    {"pc as an offset", false, "refused by the decoder"},
    {"a halfword as user mode", false, "the ARM7 has no such form and does the ordinary one: refused by the decoder"},
    {"a product with both halves in one register", false, "refused by the decoder"},
    {"swp of pc", false, "refused by the decoder"},
    {"pc into a status register", false, "refused by the decoder"},
    {"msr that names no field", false, "refused by the decoder"},
    {"cmp of pc in Thumb state", false, "refused by the decoder"},
    {"add pc, pc in Thumb state", false, "refused by the decoder"},
    {"bx pc from an address that is no multiple of 4", false, "refused by the decoder"},
};

bool holds(uint32_t cond, uint32_t cpsr) {
    const bool n = cpsr >> 31, z = cpsr >> 30 & 1, c = cpsr >> 29 & 1, v = cpsr >> 28 & 1;
    const bool all[] = {z, !z, c, !c, n, !n, v, !v, c && !z, !c || z, n == v, n != v, !z && n == v, z || n != v, true, false};
    return all[cond & 15];
}

Row thumb_row(uint32_t w, uint32_t address) {
    if (w >> 8 == 0xDE) return UndefinedBranch;
    if (w >> 8 == 0x47 && (w & 0x87)) return Fields;
    if ((w & 0xF0FF) == 0xC000 || (w & 0xF7FF) == 0xB400) return NoRegisters;
    if ((w & 0xFF87) == 0x4587) return ComparePc;
    if (w == 0x44FF) return AddPcPc;
    return w == 0x4778 && (address & 2) ? BxPc : kRows;
}
Row arm_row(const Case& c) {
    const uint32_t w = c.word, rn = w >> 16 & 15, rd = w >> 12 & 15, rs = w >> 8 & 15, rm = w & 15;
    const bool pre = w >> 24 & 1, moves = !pre || (w >> 21 & 1), user = !pre && (w >> 21 & 1), immediate = w >> 22 & 1;
    if ((w & 0x0FBFF000) == 0x010FF000) return MrsPc;
    if ((w & 0x0F0000F0) == 0x00000090) {
        if (rn == 15 || rd == 15 || rs == 15 || rm == 15) return MultiplyPc;
        if (!(w & 0x0FE00000) && rd) return Fields;
        return (w >> 23 & 1) && rn == rd ? OneRegister : kRows;
    }
    if ((w & 0x0FB000F0) == 0x01000090) return rn == 15 ? SwpAtPc : rd == 15 || rm == 15 ? SwpOfPc : kRows;
    if ((w & 0x0E000090) == 0x00000090) {
        if (user) return UserHalfword;
        if (!immediate && rs) return Fields;
        if (rn == 15 && moves) return HalfwordMovesPc;
        if (rd == 15) return PcIsNoByte;
        return !immediate && rm == 15 ? PcAsOffset : kRows;
    }
    if ((w >> 26 & 3) == 1) {
        if (rn == 15 && moves) return TransferMovesPc;
        if ((w >> 25 & 1) && rm == 15) return PcAsOffset;
        return rd == 15 && ((w >> 22 & 1) || user) ? PcIsNoByte : kRows;
    }
    if ((w >> 25 & 7) == 4) {
        if (!(w & 0xFFFF)) return NoRegisters;
        return rn != 15 ? kRows : w >> 20 & 1 ? LdmAtPc : StmAtPc;
    }
    if ((w & 0x0FB0FFF0) == 0x0120F000) {
        if (rm == 15) return MsrOfPc;
        if (!rn) return MsrOfNothing;
        arm_suite::State s = c.before;
        const uint32_t mode = s.cpsr & nue::legacy::arm::kModeBits;
        const bool changes = !(w >> 22 & 1) && (rn & 1) && mode != nue::legacy::arm::kModeUser && holds(w >> 28, s.cpsr);
        return changes && (arm_suite::reg(s, mode, rm) & arm_suite::kThumbBit) ? MsrToThumb : kRows;
    }
    if ((w & 0x0FFFF000) == 0x0360F000) return MsrOfNothing;
    if (!(w >> 26 & 3) && (w & 0x01900000) != 0x01000000) {
        const uint32_t op = w >> 21 & 15;
        if ((op >= 8 && op < 12 && rd) || ((op == 13 || op == 15) && rn)) return Fields;
        if (!(w >> 25 & 1) && (w >> 4 & 1) && rs == 15) return ShiftByPc;
    }
    return kRows;
}

}  // namespace

const Aside* aside(const Case& c) {
    const Row row = arm_suite::thumb(c.before) ? thumb_row(c.word, c.address) : arm_row(c);
    return row == kRows ? nullptr : &kAsides[row];
}
std::span<const Aside> asides() { return kAsides; }

}  // namespace single_step
