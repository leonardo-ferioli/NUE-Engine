// Rotates and shifts. Owner: package ppc-integer. Ported from src/legacy/x360/recomp/recompiler.cpp (docs/THIRD_PARTY_PPC.md).
//
// The compilers write every shift by a constant, every mask and every bit field as a rotate with a mask. Here a rotate that only shifts is printed as a shift, and a
// mask that cuts nothing is left out: the C++ compiler would find it out too, but people read this code.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

void record(Emitter& e) { if (e.i.record()) e.record(e.i.ra()); }

// The bits `first` to `last` of a register of 32 or 64 bits, 0 being the most significant one. When first > last they are the ones before `last` and after `first`.
uint64_t mask(uint32_t first, uint32_t last, uint32_t width) {
    const uint64_t all = width == 64 ? ~uint64_t(0) : 0xFFFFFFFFu;
    const auto from = [&](uint32_t bit) { return bit >= width ? uint64_t(0) : all >> bit; };
    const uint64_t up_to = all & ~from(last + 1);
    return first <= last ? from(first) & up_to : from(first) | up_to;
}

// `value` rotated to the left by n, and the mask: an expression.
std::string rotated(const std::string& value, uint32_t width, uint32_t n, uint64_t m) {
    const uint64_t all = width == 64 ? ~uint64_t(0) : 0xFFFFFFFFu;
    const uint64_t round = (uint64_t(1) << n) - 1;                      // the places of the bits that come round from the top
    std::string text = value;
    uint64_t possible = all;                                            // the bits of the text that may be 1
    if (n != 0 && !(m & round)) { text = fmt::format("{} << {}", value, n); possible = all & ~round; }
    else if (n != 0 && !(m & ~round)) { text = fmt::format("{} >> {}", value, width - n); possible = round; }
    else if (n != 0) return m == all ? fmt::format("__builtin_rotateleft{}({}, {})", width, value, n) : fmt::format("__builtin_rotateleft{}({}, {}) & 0x{:X}", width, value, n, m);
    if (!(possible & ~m)) return text;
    return n == 0 ? fmt::format("{} & 0x{:X}", text, m) : fmt::format("({}) & 0x{:X}", text, m);
}

std::string word(Emitter& e) { return e.r(e.i.rd()) + ".u32"; }
std::string doubleword(Emitter& e) { return e.r(e.i.rd()) + ".u64"; }
// A 64-bit processor rotates the word twice over, one copy in each half, under a mask of 64 bits: a mask that wraps lets the upper copy through.
std::string word_twice(Emitter& e) { return fmt::format("(uint64_t({0}) << 32 | {0})", word(e)); }
bool wraps(Emitter& e) { return e.cpu.mode64 && e.i.rc() > e.i.me(); }

void insert(Emitter& e, const std::string& value, uint64_t m, uint64_t all) {
    const char* part = all == 0xFFFFFFFFu ? "u32" : "u64";
    if (m == all) e.line("{}.u64 = {};", e.r(e.i.ra()), value);
    else e.line("{0}.u64 = ({1}) | ({0}.{2} & 0x{3:X});", e.r(e.i.ra()), value, part, all & ~m);
}

void word_with_mask(Emitter& e) {
    const Insn& i = e.i;
    if (wraps(e)) e.line("{}.u64 = {};", e.r(i.ra()), rotated(word_twice(e), 64, i.rb(), mask(i.rc() + 32, i.me() + 32, 64)));
    else e.line("{}.u64 = {};", e.r(i.ra()), rotated(word(e), 32, i.rb(), mask(i.rc(), i.me(), 32)));
}
void word_insert(Emitter& e) {
    const Insn& i = e.i;
    const uint64_t m = mask(i.rc(), i.me(), 32);
    if (wraps(e)) {
        const uint64_t wide = mask(i.rc() + 32, i.me() + 32, 64);
        insert(e, rotated(word_twice(e), 64, i.rb(), wide), wide, ~uint64_t(0));
    } else insert(e, rotated(word(e), 32, i.rb(), m), m, e.cpu.mode64 ? ~uint64_t(0) : 0xFFFFFFFFu);      // the Cell keeps the upper half
}
void word_by_register(Emitter& e) {
    const Insn& i = e.i;
    const bool twice = wraps(e);
    const uint64_t m = twice ? mask(i.rc() + 32, i.me() + 32, 64) : mask(i.rc(), i.me(), 32);
    const std::string value = fmt::format("__builtin_rotateleft{}({}, {}.u32 & 31)", twice ? 64 : 32, twice ? word_twice(e) : word(e), e.r(i.rb()));
    if (m == (twice ? ~uint64_t(0) : 0xFFFFFFFFu)) e.line("{}.u64 = {};", e.r(i.ra()), value);
    else e.line("{}.u64 = {} & 0x{:X};", e.r(i.ra()), value, m);
}
void doubleword_with_mask(Emitter& e, uint32_t n, uint64_t m) { e.line("{}.u64 = {};", e.r(e.i.ra()), rotated(doubleword(e), 64, n, m)); }
void doubleword_by_register(Emitter& e, uint64_t m) {
    const std::string value = fmt::format("__builtin_rotateleft64({}, {}.u32 & 63)", doubleword(e), e.r(e.i.rb()));
    if (m == ~uint64_t(0)) e.line("{}.u64 = {};", e.r(e.i.ra()), value);
    else e.line("{}.u64 = {} & 0x{:X};", e.r(e.i.ra()), value, m);
}

// The amount of a shift by a register has one bit more than the width needs: with it set nothing of the register is left.
void shift(Emitter& e, const char* op, uint32_t width) {
    e.line("{0}.u64 = {1}.u32 & {2} ? 0 : {3}.u{2} {4} ({1}.u32 & {5});", e.r(e.i.ra()), e.r(e.i.rb()), width, e.r(e.i.rd()), op, width - 1);
}
// CA: the number was negative and a 1 was shifted out, which is what a division by a power of two needs to round towards zero (addze).
void shift_algebraic(Emitter& e, uint32_t width) {
    e.line("{{ const int64_t x = {}.s{}; const uint32_t n = {}.u32 & {};", e.r(e.i.rd()), width, e.r(e.i.rb()), 2 * width - 1);
    if (width == 32) {                                                  // n < 64, and x has its sign in the upper half
        e.line("{}.ca = x < 0 && (uint64_t(x) & ((uint64_t(1) << n) - 1)) != 0;", e.xer());
        e.line("{}.s64 = x >> n; }}", e.r(e.i.ra()));
    } else {
        e.line("{}.ca = x < 0 && (n > 63 || (uint64_t(x) & ((uint64_t(1) << n) - 1)) != 0);", e.xer());
        e.line("{}.s64 = x >> (n > 63 ? 63 : n); }}", e.r(e.i.ra()));
    }
}
void shift_algebraic_by(Emitter& e, uint32_t width, uint32_t n) {
    const std::string from = e.r(e.i.rd()), to = e.r(e.i.ra());
    if (n == 0) {
        e.line("{}.ca = 0;", e.xer());
        e.line("{}.s64 = {}.s{};", to, from, width);
        return;
    }
    e.line("{0}.ca = {1}.s{2} < 0 && ({1}.u{2} & 0x{3:X}) != 0;", e.xer(), from, width, (uint64_t(1) << n) - 1);
    e.line("{}.s64 = {}.s{} >> {};", to, from, width, n);
}
}  // namespace

bool emit_rotate(Emitter& e) {
    const Insn& i = e.i;
    const auto n = [&] { return uint32_t(i.operand(Field::SH64)); };    // six bits that do not lie together
    const auto m = [&] { return uint32_t(i.operand(Field::MB64)); };    // MB or ME
    switch (i.op) {
        case Op::rlwinm: word_with_mask(e); break;
        case Op::rlwimi: word_insert(e); break;
        case Op::rlwnm: word_by_register(e); break;
        case Op::slw: shift(e, "<<", 32); break;
        case Op::srw: shift(e, ">>", 32); break;
        case Op::sraw: shift_algebraic(e, 32); break;
        case Op::srawi: shift_algebraic_by(e, 32, i.rb()); break;
        case Op::rldicl: doubleword_with_mask(e, n(), mask(m(), 63, 64)); break;
        case Op::rldicr: doubleword_with_mask(e, n(), mask(0, m(), 64)); break;
        case Op::rldic: doubleword_with_mask(e, n(), mask(m(), 63 - n(), 64)); break;
        case Op::rldimi: { const uint64_t bits = mask(m(), 63 - n(), 64); insert(e, rotated(doubleword(e), 64, n(), bits), bits, ~uint64_t(0)); break; }
        case Op::rldcl: doubleword_by_register(e, mask(m(), 63, 64)); break;
        case Op::rldcr: doubleword_by_register(e, mask(0, m(), 64)); break;
        case Op::sld: shift(e, "<<", 64); break;
        case Op::srd: shift(e, ">>", 64); break;
        case Op::srad: shift_algebraic(e, 64); break;
        case Op::sradi: shift_algebraic_by(e, 64, n()); break;
        default: return false;
    }
    record(e);
    return true;
}

}  // namespace nue::legacy::ppc::tool
