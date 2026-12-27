// Single bits, tas, shifts and rotations.
#include "processor.hpp"

namespace nue::legacy::m68k {

// btst, bchg, bclr, bset, with the number in the instruction (`counted`) or in a register: one of 32 bits of a data register, one of 8 in memory. Z is what the bit was, the other way round.
void Processor::bit(unsigned op, bool counted) {
    enum { kTest, kChange, kClear, kSet };
    const unsigned mode = mode_of(op), what = op >> 6 & 3, reg = op & 7;
    const unsigned modes = what != kTest ? kAlterable : counted ? kDataModes & ~(1u << kImmediate) : kDataModes;
    if (!allowed(modes, mode)) return illegal();
    const uint32_t number = counted ? fetch() : d_[op >> 9 & 7];
    const uint32_t one = 1u << (number & (mode == kData ? 31 : 7));
    uint32_t at = 0, value;
    if (mode == kData) {
        value = d_[reg];
        idle(what == kTest ? 2 : (one > 0xFFFF ? 4 : 2) + (what == kClear ? 2 : 0));
    } else if (mode == kImmediate) {
        value = fetch_immediate(1);
        idle(2);
    } else {
        at = address(mode, reg, 1);
        value = read8(at);
    }
    set_flags(kZ, value & one ? 0 : kZ);
    if (what == kTest) return;
    value = what == kChange ? value ^ one : what == kClear ? value & ~one : value | one;
    if (mode == kData) d_[reg] = value;
    else write8(at, value);
}

// Reads and writes in one cycle that nobody else on the bus can come between.
void Processor::test_and_set(unsigned op) {
    const unsigned mode = mode_of(op), reg = op & 7;
    if (!allowed(kAlterable, mode)) return illegal();
    if (mode == kData) {
        logic(d_[reg], 1);
        d_[reg] |= 0x80;
        return;
    }
    const uint32_t at = address(mode, reg, 1);
    const uint32_t value = read8(at);
    logic(value, 1);
    idle(2);
    write8(at, value | 0x80);
}

// asl asr lsl lsr roxl roxr rol ror: a register by 1 to 8 or by the lower six bits of another, a word in memory by one.
void Processor::shift(unsigned op) {
    const unsigned size = size_of(op), reg = op & 7, field = op >> 9 & 7;
    const bool left = (op & 0x100) != 0;
    if (size == 0) {
        const unsigned mode = mode_of(op);
        if (field > 3 || !allowed(kMemoryAlterable, mode)) return illegal();
        const uint32_t at = address(mode, reg, 2);
        const uint32_t value = read16(at);
        return write16(at, shift(field, left, value, 2, 1));
    }
    const unsigned count = op & 0x20 ? d_[field] & 63 : field ? field : 8;
    set_d(reg, shift(op >> 3 & 3, left, d_[reg] & mask(size), size, count), size);
    idle((size == 4 ? 4 : 2) + 2 * int(count));
}

// One place at a time, as the chip does it. By nothing: C is cleared, or X for the rotations through X, and X stays.
uint32_t Processor::shift(unsigned what, bool left, uint32_t value, unsigned size, unsigned count) {
    enum { kArithmetic, kLogical, kThroughX, kRotate };
    const uint32_t upper = top(size);
    uint32_t extra = x(), out = what == kThroughX ? extra : 0;
    bool changed = false;                                           // the sign, on the way: V of asl
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t was = value;
        out = left ? (value & upper) != 0 : value & 1;
        const uint32_t in = what == kThroughX ? extra : what == kRotate ? out : what == kArithmetic && !left ? (value & upper) != 0 : 0;
        value = left ? (value << 1 | in) & mask(size) : value >> 1 | (in ? upper : 0);
        if ((value ^ was) & upper) changed = true;
        if (what != kRotate) extra = out;
    }
    set_flags(kConditions, nz(value, size) | (out ? kC : 0u) | (extra ? kX : 0u) | (what == kArithmetic && left && changed ? kV : 0u));
    return value;
}

}  // namespace nue::legacy::m68k
