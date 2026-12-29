// What an instruction of these tests can see: eight vector registers, four general ones, the two registers of floating point, and a piece of memory. And lanes, the slow
// way: a register is one number of 128 bits, a lane some bits of it.
#pragma once
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace vector_test {

using U128 = unsigned __int128;
using I128 = __int128;

struct State {
    U128 v[8];                                                              // v0 to v6, and v31: lists of registers go on from it to v0
    uint64_t x[4];                                                          // x2 is an address in `memory`, here its distance from the start
    uint64_t fpcr, fpsr;
    uint8_t memory[96];
    bool operator==(const State&) const = default;
};
inline uint32_t place(uint32_t r) {                                         // of a vector register
    if (r > 6 && r != 31) throw std::runtime_error("these tests have no v" + std::to_string(r));
    return r == 31 ? 7 : r;
}

inline uint64_t mask(int bits) { return bits == 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1; }
inline uint64_t get(U128 v, int bits, int i) { return uint64_t(v >> (bits * i)) & mask(bits); }
inline void put(U128& v, int bits, int i, uint64_t x) { v = (v & ~(U128(mask(bits)) << (bits * i))) | U128(x & mask(bits)) << (bits * i); }
inline I128 number(uint64_t x, int bits, bool is_unsigned) { return is_unsigned || !(x >> (bits - 1) & 1) ? I128(x) : I128(x) - (I128(1) << bits); }

inline std::string text(const State& s) {
    std::string out;
    char part[64];
    for (int k = 0; k < 8; ++k) {
        std::snprintf(part, sizeof part, "%sv%d %016llx_%016llx", k == 4 ? "\n        " : k ? " " : "", k == 7 ? 31 : k, static_cast<unsigned long long>(s.v[k] >> 64), static_cast<unsigned long long>(s.v[k]));
        out += part;
    }
    for (int k = 0; k < 4; ++k) std::snprintf(part, sizeof part, "%sx%d %llx", k ? " " : "\n        ", k, static_cast<unsigned long long>(s.x[k])), out += part;
    std::snprintf(part, sizeof part, " fpcr %llx fpsr %llx", static_cast<unsigned long long>(s.fpcr), static_cast<unsigned long long>(s.fpsr));
    out += part;
    for (size_t k = 0; k < sizeof s.memory; ++k) std::snprintf(part, sizeof part, "%s%02x", k == 0 ? "\n        " : k % 8 ? "" : " ", s.memory[k]), out += part;
    return out;
}

}  // namespace vector_test
