// A guest of 3,500 small functions, made at random from fixed numbers: single instructions of every class, sequences and branches without memory, and some control flow
// written by hand. The program that writes the guest and the one that runs it both make it, and get the same.
//
// After the instruction test of ndskit, https://github.com/vs-sr-dev/ndskit, commit 3d7135b, recomp/selftest.py (MIT, Copyright (c) 2026 Samuele Voltan;
// licenses/ndskit-MIT.txt), translated to C++ and changed: more is let in, because the interpreter that judges here knows it.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace random_guest {

inline constexpr uint32_t kCode = 0x02000000, kData = 0x02200000, kDataBytes = 0x40000;

// The same numbers on every machine: splitmix64.
class Random {
public:
    explicit Random(uint64_t seed) : state_(seed) {}
    uint32_t bits(uint32_t n) { return uint32_t(next() >> (64 - n)); }                              // 1 to 32
    uint32_t below(uint32_t n) { return uint32_t((next() >> 32) * n >> 32); }
    bool percent(uint32_t p) { return below(100) < p; }
private:
    uint64_t next() {
        uint64_t z = state_ += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return z ^ z >> 31;
    }
    uint64_t state_;
};

struct Tested {
    uint32_t key = 0;
    std::string kind;                   // of function: what is counted together
    std::string text;                   // the instruction, or what it is about
    uint16_t bases = 0, small = 0;      // registers that have to point into the data, and those that have to be small numbers. A bit each
    bool aligned = false;               // all of them multiples of 4
    bool any_mode = true;               // also in user mode
};
struct Guest {
    std::vector<uint8_t> code;          // at kCode
    std::vector<Tested> functions;
};
Guest make(nue::legacy::arm::Isa isa);
std::vector<uint8_t> make_data();                                                                   // kDataBytes of them
void control_flow(class Builder& b, bool v5);                                                       // control.cpp

}  // namespace random_guest
