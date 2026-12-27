// Products and quotients, and how long the chip takes for them: it works bit by bit, so the time depends on the numbers.
#include "processor.hpp"

#include <bit>

namespace nue::legacy::m68k {

// 38 clocks, and 2 for every addition: for each 1 of the factor (mulu), for each place where a 0 stands beside a 1 (muls; behind the lowest bit there is a 0).
void Processor::multiply(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kDataModes, mode)) return illegal();
    const uint32_t factor = source(mode, op & 7, 2);
    uint32_t& d = d_[op >> 9 & 7];
    uint32_t additions = factor;
    if (op & 0x100) {
        d = extend(factor, 2) * extend(d, 2);
        additions = (factor ^ factor << 1) & 0xFFFF;
    } else {
        d = factor * (d & 0xFFFF);
    }
    logic(d, 4);
    idle(34 + 2 * std::popcount(additions));
}

// A long word by a word: the remainder in the upper half, the quotient in the lower. One that does not fit leaves the register as it is.
void Processor::divide(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kDataModes, mode)) return illegal();
    const uint32_t divisor = source(mode, op & 7, 2);
    uint32_t& d = d_[op >> 9 & 7];
    if (divisor == 0) {
        set_flags(kN | kZ | kV | kC, 0);
        return exception(kDivideByZero, 8, pc_);
    }
    if (op & 0x100) divide_signed(d, divisor);
    else divide_unsigned(d, divisor);
}

// Fifteen steps of 8 clocks at the most: shift the rest, subtract the divisor if it fits. A step is shorter by 4 when a 1 was shifted out (it fits without a look), by 2 when it fits after a look.
void Processor::divide_unsigned(uint32_t& destination, uint32_t divisor) {
    const uint32_t dividend = destination;
    if (dividend >> 16 >= divisor) {
        set_flags(kN | kZ | kV | kC, kN | kV);
        return idle(6);
    }
    int clocks = 72;
    uint32_t rest = dividend;
    const uint32_t place = divisor << 16;
    for (int i = 0; i < 15; ++i) {
        const bool out = rest >> 31 != 0;
        rest <<= 1;
        if (out) {
            rest -= place;
        } else {
            clocks += 4;
            if (rest >= place) {
                rest -= place;
                clocks -= 2;
            }
        }
    }
    idle(clocks);
    const uint32_t quotient = dividend / divisor;
    destination = dividend % divisor << 16 | quotient;
    logic(quotient, 2);
}

// The chip divides the magnitudes, 2 clocks more for every 0 among the upper 15 bits of the quotient, and puts the signs on afterwards. Whether it fits is looked at twice: before, for a magnitude of 16 bits, and after,
// with the sign.
void Processor::divide_signed(uint32_t& destination, uint32_t divisor) {
    const uint32_t dividend = destination;
    const bool negative = dividend >> 31 != 0, by_negative = divisor >> 15 != 0;
    const uint32_t a = negative ? 0 - dividend : dividend;
    const uint32_t b = by_negative ? 0x10000 - divisor : divisor;
    int clocks = negative ? 10 : 8;
    if (a >> 16 >= b) {
        set_flags(kN | kZ | kV | kC, kN | kV);
        return idle(clocks + 4);
    }
    const uint32_t quotient = a / b, rest = a % b;
    clocks += 110 + (by_negative ? 0 : negative ? 2 : -2) + 2 * (15 - std::popcount(quotient & 0xFFFE));
    idle(clocks);
    if (quotient > (negative != by_negative ? 0x8000u : 0x7FFFu)) return set_flags(kN | kZ | kV | kC, kN | kV);
    const uint32_t signed_quotient = negative != by_negative ? 0 - quotient : quotient;
    destination = (negative ? 0 - rest : rest) << 16 | (signed_quotient & 0xFFFF);
    logic(signed_quotient, 2);
}

}  // namespace nue::legacy::m68k
