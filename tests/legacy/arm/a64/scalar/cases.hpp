// The functions of cases.inc and the states of the processor that each is run with. make_cases.py has the same in Python: it says what they have to leave.
#pragma once
#include <cstdint>
#include <cstring>

namespace a64_cases {

inline constexpr uint64_t kImage = 0x6100000000, kWindow = 0x6000000000;            // where the image and the memory are, so that addresses too can be compared
inline constexpr uint32_t kFirst = 0x1000, kData = 0x80000, kDataBytes = 4096, kWindowBytes = 256, kInputs = 16;

enum Kind : uint32_t { Plain, Base, Aligned, Index };                                // x1 anything; x1 an address; aligned to 16 bytes; x1 an address and x2 a small index
struct Case { const char* name; Kind kind; uint64_t hash; uint32_t words[20]; };
#define CASE(name, kind, hash, ...) {name, Kind(kind), hash, {__VA_ARGS__}},
inline constexpr Case kCases[] = {
#include "cases.inc"
};
#undef CASE
inline constexpr uint32_t kCaseCount = sizeof kCases / sizeof kCases[0];
inline uint32_t word_count(const Case& c) { uint32_t n = 20; while (!c.words[n - 1]) --n; return n; }

struct Random {                                                                      // splitmix64
    uint64_t s;
    uint64_t next() {
        uint64_t z = s += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return z ^ z >> 31;
    }
};

struct State {
    uint64_t x[8], sp, nzcv, v[8], memory[kWindowBytes / 8];
    uint64_t hash() const {
        uint64_t words[sizeof(State) / 8], h = 0xCBF29CE484222325ull;
        std::memcpy(words, this, sizeof words);
        for (const uint64_t w : words) { h = (h ^ w) * 0x100000001B3ull; h ^= h >> 29; }
        return h;
    }
};
inline State start(uint32_t index, uint32_t turn) {
    static constexpr uint64_t kWords[] = {0, 1, 2, 3, 31, 32, 63, 64, ~0ull, ~0ull - 1, 1ull << 63, (1ull << 63) - 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0xFFFFFFFF00000000,
                                          0x8000000080000000, 0x7FFFFFFF7FFFFFFF, 0x0123456789ABCDEF, 0x00FF00FF00FF00FF, 0xFFFFFFFF80000000, 0xFFFFFFFF7FFFFFFF, 0x5555555555555555};
    const Case& what = kCases[index];
    Random n{uint64_t(index) << 8 | turn};
    State s;
    for (uint64_t& x : s.x) { const uint64_t v = n.next(); x = v & 3 ? kWords[(v >> 8) % (sizeof kWords / 8)] : n.next(); }
    s.sp = kWindow + 64 + 16 * (n.next() & 3);
    s.nzcv = n.next() & 15;
    for (uint64_t& v : s.v) v = n.next();
    for (uint64_t& m : s.memory) m = n.next();
    const uint64_t base = n.next();
    if (what.kind != Plain) s.x[1] = kWindow + 64 + (base & (what.kind == Aligned ? 0x30 : 63));
    if (what.kind == Index) {                                                        // -3 to 3 in as many bits as the form reads, and dirt above them
        const uint64_t v = n.next();
        const bool is_signed = what.words[0] >> 15 & 1, wide = what.words[0] >> 13 & 1;
        const uint64_t small = is_signed || wide ? v % 7 - 3 : v & 3;
        s.x[2] = wide ? small : (v & 0xFFFFFFFF00000000) | (small & 0xFFFFFFFF);
    }
    return s;
}
inline void fill_data(uint8_t* to) {                                                 // the constants at kData
    Random n{0xDA7A};
    for (uint32_t at = 0; at < kDataBytes; at += 8) { const uint64_t v = n.next(); std::memcpy(to + at, &v, 8); }
}

}  // namespace a64_cases
