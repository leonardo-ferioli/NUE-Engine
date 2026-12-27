// Decimal numbers, two digits in a byte: abcd, sbcd, nbcd. The chip makes the binary sum and then corrects it, and everything that the manual leaves open follows from that: digits above 9 are corrected like any
// other number, N is the upper bit of the result, and V says that the correction turned that bit on (a sum) or off (a difference).
#include "processor.hpp"

namespace nue::legacy::m68k {

uint32_t Processor::add_decimal(uint32_t a, uint32_t b) {
    const uint32_t sum = a + b + x();
    const bool over = sum > 0x99;
    const uint32_t correction = ((a & 15) + (b & 15) + x() > 9 ? 0x06u : 0u) + (over ? 0x60u : 0u);
    const uint32_t result = (sum + correction) & 0xFF;
    set_flags(kConditions, (over ? kC | kX : 0u) | (result & 0x80 ? kN : 0u) | (~sum & result & 0x80 ? kV : 0u) | (result == 0 ? sr_ & kZ : 0u));
    return result;
}

// a - b
uint32_t Processor::subtract_decimal(uint32_t a, uint32_t b) {
    const int32_t difference = int32_t(a) - int32_t(b) - int32_t(x());
    const int32_t digit = int32_t(a & 15) - int32_t(b & 15) - int32_t(x());
    const int32_t corrected = difference - (digit < 0 ? 0x06 : 0) - (difference < 0 ? 0x60 : 0);
    const uint32_t result = uint32_t(corrected) & 0xFF;
    set_flags(kConditions, (corrected < 0 ? kC | kX : 0u) | (result & 0x80 ? kN : 0u) | (uint32_t(difference) & ~result & 0x80 ? kV : 0u) | (result == 0 ? sr_ & kZ : 0u));
    return result;
}

// abcd, sbcd: between two registers, or in memory backwards.
void Processor::decimal(unsigned op, bool adds) {
    const unsigned x_reg = op >> 9 & 7, y = op & 7;
    const bool memory = (op & 8) != 0;
    idle(2);
    const uint32_t b = memory ? before(y, 1) : d_[y] & 0xFF;
    const uint32_t a = memory ? before(x_reg, 1) : d_[x_reg] & 0xFF;
    const uint32_t result = adds ? add_decimal(a, b) : subtract_decimal(a, b);
    if (memory) write8(a_[x_reg], result);
    else set_d(x_reg, result, 1);
}

void Processor::negate_decimal(unsigned op) {
    const unsigned mode = mode_of(op), reg = op & 7;
    if (!allowed(kAlterable, mode)) return illegal();
    if (mode == kData) {
        set_d(reg, subtract_decimal(0, d_[reg] & 0xFF), 1);
        return idle(2);
    }
    const uint32_t at = address(mode, reg, 1);
    const uint32_t value = read8(at);
    write8(at, subtract_decimal(0, value));
}

}  // namespace nue::legacy::m68k
