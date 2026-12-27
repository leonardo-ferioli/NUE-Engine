// ldm and stm. The lowest register is always at the lowest address, and the low two bits of the address do not count.
//
// With the base in the list the processors differ, and what follows is what they do and not what the manual promises:
//   stm   ARM7TDMI, ARM11: the base moves after the first store, so one that is not the first of the list is stored as it is afterwards. ARM946E-S: stored as it was
//   ldm   ARM7TDMI, ARM11, and Thumb everywhere: the loaded value stays. ARM946E-S in ARM state: the moved base stays, unless it is the last of several registers
// With ^ the registers of the list are those of user mode. The address comes from the base of the mode that runs, but where the base goes the ARM7TDMI writes into the register
// of user mode as well (the recorded cases of SingleStepTests have it, and three emulators agree); of the others nothing is recorded, and they move the one of the mode that runs.
// A load into pc leaves its value in `v15`, and branch.cpp goes on from there.
#include "a32/emit/writer.hpp"

#include <bit>

namespace nue::legacy::arm::tool::a32 {
namespace {
std::string at(uint32_t offset) { return offset ? fmt::format("a + {}", offset) : "a"; }
}  // namespace

bool emit_block(Writer& w, const Instr& i) {
    if (i.op != Op::Ldm && i.op != Op::Stm) return false;
    const uint32_t bytes = uint32_t(std::popcount(i.list)) * 4;
    const bool v5 = w.unit.program.isa == Isa::V5TE;
    const std::string base = fmt::format("c.r[{}]", i.rn);
    const bool user = i.user && !(i.op == Op::Ldm && i.list >> 15);     // with pc in the list of an ldm the ^ is an exception return, and the registers are the ones of this mode
    const bool user_base = user && w.unit.program.isa == Isa::V4T;
    const auto move = [&] { if (user_base) w.line("a32_set_user_register(c, {}, next);", i.rn); else w.line("{} = next;", base); };
    const uint32_t down = i.add ? 0 : i.pre ? bytes : bytes - 4;
    w.line("const uint32_t a = {}{};", base, i.add ? (i.pre ? " + 4" : "") : down ? fmt::format(" - {}", down) : "");
    if (i.writeback) w.line("const uint32_t next = {} {} {};", base, i.add ? "+" : "-", bytes);
    uint32_t offset = 0;
    if (i.op == Op::Stm) {
        for (int n = 0; n < 16; ++n) {
            if (!(i.list >> n & 1)) continue;
            w.line("A32_ST32({}, {});", at(offset), i.user && n < 15 ? fmt::format("a32_user_register(c, {})", n) : w.reg(i, n, i.thumb ? 0 : 4));
            if (offset == 0 && i.writeback && !v5) move();
            offset += 4;
        }
        if (i.writeback && v5) move();
        return true;
    }
    const bool base_wins = v5 && !i.thumb && (i.list >> i.rn & 1) && (i.list == 1u << i.rn || i.list >> (i.rn + 1));
    for (int n = 0; n < 16; ++n) {
        if (!(i.list >> n & 1)) continue;
        w.line("const uint32_t v{} = A32_LD32({});", n, at(offset));
        offset += 4;
    }
    if (i.writeback && !base_wins) move();
    for (int n = 0; n < 15; ++n) {
        if (!(i.list >> n & 1)) continue;
        if (user) w.line("a32_set_user_register(c, {0}, v{0});", n);
        else w.line("c.r[{0}] = v{0};", n);
    }
    if (i.writeback && base_wins) move();
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
