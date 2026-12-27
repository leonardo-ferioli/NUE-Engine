// Numbers made by chance, the same on every host and in every run (xorshift, Marsaglia).
#pragma once

#include <cstdint>

namespace nue::legacy::sh::test {

class Chance {
public:
    explicit Chance(uint32_t seed) : state_(seed ? seed : 1) {}
    uint32_t bits() { state_ ^= state_ << 13; state_ ^= state_ >> 17; state_ ^= state_ << 5; return state_; }
    uint32_t below(uint32_t n) { return (bits() >> 7) % n; }
    uint32_t number() {                                            // one in four at an edge
        static constexpr uint32_t edges[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFE0, 0xFFFFFFFE, 0xFFFFFFFF};
        return below(4) ? bits() : edges[below(16)];
    }
    // The bits of a single, or of the upper half of a double, of an ordinary size; anything at all now and then.
    uint32_t real() { const uint32_t v = bits(); return below(4) ? (v & 0x807FFFFFu) | (120 + below(16)) << 23 : v; }
private:
    uint32_t state_;
};

}  // namespace nue::legacy::sh::test
