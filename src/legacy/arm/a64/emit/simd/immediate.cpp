// movi, mvni, fmov, orr and bic with a number: eight bits, and four that say what becomes of them. The text has the finished number.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {
namespace {

uint64_t repeated(uint64_t value, uint32_t bits) {
    for (; bits < 64; bits *= 2) value |= value << bits;
    return value;
}
// AdvSIMDExpandImm of the manual, without the inversion that `op` means for mvni and bic.
uint64_t expanded(uint32_t mode, bool op, uint64_t eight) {
    if (mode < 8) return repeated(eight << (8 * (mode >> 1)), 32);
    if (mode < 12) return repeated(eight << (8 * (mode >> 1 & 1)), 16);
    if (mode < 14) return repeated(mode == 12 ? eight << 8 | 0xFF : eight << 16 | 0xFFFF, 32);    // ones behind it
    if (mode == 14 && !op) return repeated(eight, 8);
    uint64_t value = 0;
    if (mode == 14) {                                                                            // each bit is a byte
        for (uint32_t bit = 0; bit < 8; ++bit) if (eight >> bit & 1) value |= uint64_t(0xFF) << (8 * bit);
        return value;
    }
    const uint64_t minus = eight >> 7, high = eight >> 6 & 1, rest = eight & 63;                 // a sign, an exponent from -3 to 4, 4 bits behind the point
    if (!op) return repeated(minus << 31 | (high ? 0x1F : 0x20) << 25 | rest << 19, 32);
    return minus << 63 | uint64_t(high ? 0xFF : 0x100) << 54 | rest << 48;
}

}  // namespace

bool emit_immediates(Writer& w, const Insn& i) {
    if (!i.is(A64Op::MOVI) && !i.is(A64Op::FMOV_2)) return false;
    const uint32_t mode = i.bits(15, 12), d = rd(i);
    const bool op = i.bits(29, 29), into = mode < 12 && (mode & 1);
    if (mode == 15 && op && !full(i)) return w.refuse(i, kNoPair), true;
    uint64_t value = expanded(mode, op, i.bits(18, 16) << 5 | i.bits(9, 5));
    if (op && mode < 14 && !into) value = ~value;
    const char* const name = op ? "bic" : "orr";
    if (full(i)) {
        const std::string text = value ? fmt::format("a64_dup<uint64_t, 2>(0x{:X}ull)", value) : "0";
        if (into) w.line("c.v[{0}] = a64_{1}(c.v[{0}], {2});", d, name, text);
        else w.line("c.v[{}] = {};", d, text);
    } else if (into) w.line("c.v[{0}] = a64_low(a64_{1}(c.v[{0}], 0x{2:X}ull));", d, name, value);
    else w.line("c.v[{}] = 0x{:X}ull;", d, value);
    return true;
}

}  // namespace nue::legacy::arm::tool::a64::simd
