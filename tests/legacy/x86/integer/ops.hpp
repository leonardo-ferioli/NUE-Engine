// What the tests of the helpers share: the values where instructions go wrong, a processor over a few KiB of memory, and a comparison that says which operands failed.
// Every expected result is computed another way than the helper does it: exact arithmetic in 64 bits with range checks, one bit at a time, or on paper.
#pragma once
#define X86_CONFIG_H_INCLUDED                                    // no generated configuration: a program that touches no hardware
#include "nue_legacy/x86/code.h"
#include "nue_test.h"

#include <cstdio>
#include <vector>

namespace ops_test {
using namespace nue::legacy::x86;

template <class T> std::vector<T> corners() {
    std::vector<T> out;
    for (const uint32_t v : {0u, 1u, 2u, 9u, 0x0Fu, 0x10u, 0x7Fu, 0x80u, 0xFFu, 0x100u, 0x7FFFu, 0x8000u, 0xFFFFu, 0x10000u, 0x12345678u, 0xA5A5A5A5u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFEu, 0xFFFFFFFFu}) {
        bool known = false;
        for (const T o : out) known |= o == T(v);
        if (!known) out.push_back(T(v));
    }
    return out;
}

inline uint32_t pack(const X86Flags& f) { return f.cf | f.pf << 2 | f.af << 4 | f.zf << 6 | f.sf << 7 | f.of << 11; }
inline X86Flags unpack(uint32_t v) { return {v & 1, v >> 2 & 1, v >> 4 & 1, v >> 6 & 1, v >> 7 & 1, v >> 11 & 1}; }

template <class T> int64_t value_of(T v) { return v >> (sizeof(T) * 8 - 1) ? int64_t(v) - (int64_t(1) << sizeof(T) * 8) : int64_t(v); }      // as a signed number
template <class T> void set_result(X86Flags& f, T r) {
    uint32_t ones = 0;
    for (unsigned b = 0; b < 8; ++b) ones += uint32_t(r) >> b & 1;
    f.pf = ones % 2 == 0;
    f.zf = r == 0;
    f.sf = value_of<T>(r) < 0;
}

// Counts what differs and prints the first few.
struct Compare {
    const char* name;
    int wrong = 0, seen = 0;
    explicit Compare(const char* n) : name(n) {}
    template <class T> void operator()(T a, uint32_t b, uint32_t before, T got, const X86Flags& f, T want, const X86Flags& w, uint32_t mask = X86_ARITHMETIC) {
        ++seen;
        if (got == want && ((pack(f) ^ pack(w)) & mask) == 0) return;
        if (++wrong <= 5)
            std::printf("  %s, %u bits: %X, %X with flags %03X: %X %03X, expected %X %03X (mask %03X)\n", name, unsigned(sizeof(T) * 8), unsigned(a), unsigned(b), unsigned(before), unsigned(got), unsigned(pack(f)),
                        unsigned(want), unsigned(pack(w)), unsigned(mask));
    }
    ~Compare() { CHECK_EQ(wrong, 0); CHECK(seen > 0); }
};

struct Bed {
    std::vector<uint8_t> memory;
    FunctionTable functions;
    Machine bare;
    X86Context ctx;
    explicit Bed(size_t bytes = 0x2000, Machine* machine = nullptr) : memory(bytes) { x86_init(ctx, memory.data(), functions, machine ? *machine : bare); }
    uint8_t* base() { return memory.data(); }
};

}  // namespace ops_test
