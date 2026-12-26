// ldm and stm. The lowest register is always at the lowest address. The base in the list: a load skips the new base on the ARMv4 and, on the ARMv5, when it is the last
// of several; a store writes the old base, except on the ARMv4 when it is not the first. A load into pc leaves its value in `to`: branch.cpp goes on from there.
#include "a32/emit/writer.hpp"

#include <bit>

namespace nue::legacy::arm::tool::a32 {

bool emit_block(Writer& w, const Instr& i) {
    if (i.op != Op::Ldm && i.op != Op::Stm) return false;
    const uint32_t count = uint32_t(std::popcount(i.list)), bytes = count * 4;
    const bool v4 = w.unit.program.isa == Isa::V4T, in_list = i.list >> i.rn & 1;
    const std::string base = fmt::format("c.r[{}]", i.rn);
    w.line("const uint32_t a = {}{};", base, i.add ? (i.pre ? " + 4" : "") : fmt::format(" - {}", i.pre ? bytes : bytes - 4));
    w.line("const uint32_t next = {} {} {};", base, i.add ? "+" : "-", bytes);
    uint32_t at = 0;
    if (i.op == Op::Stm) {
        for (uint32_t n = 0; n < 16; ++n) {
            if (!(i.list >> n & 1)) continue;
            std::string v = w.reg(i, int(n), i.thumb ? 0 : 4);
            if (i.user && n < 15) v = fmt::format("a32_user_register(c, {})", n);
            else if (int(n) == i.rn && i.writeback && v4 && at != 0) v = "next";
            w.line("A32_ST32(a + {}, {});", at, v);
            at += 4;
        }
        if (i.writeback) w.line("{} = next;", base);
        return true;
    }
    const bool to_pc = i.list >> 15, user = i.user && !to_pc;
    const bool last = (i.list & 0x7FFF) >> (i.rn + 1) == 0 && !to_pc;
    for (uint32_t n = 0; n < 16; ++n) {
        if (!(i.list >> n & 1)) continue;
        w.line("const uint32_t v{} = A32_LD32(a + {});", n, at);
        at += 4;
    }
    if (i.writeback && (!in_list || (!v4 && !i.thumb && (count == 1 || !last)))) w.line("{} = next;", base);
    const bool base_wins = i.writeback && in_list && !v4 && !i.thumb && (count == 1 || !last);
    for (uint32_t n = 0; n < 15; ++n) {
        if (!(i.list >> n & 1) || (int(n) == i.rn && base_wins)) continue;
        if (user) w.line("a32_set_user_register(c, {0}, v{0});", n);
        else w.line("c.r[{0}] = v{0};", n);
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
