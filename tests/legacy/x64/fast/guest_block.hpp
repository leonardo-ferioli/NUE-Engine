// What the guest of make_sequences.cpp and its host agree on, and the random numbers of both. rbx always points to the middle of a block:
//
//   -1024 .. 1024    read and written                       kFixed .. +256    integers that nothing writes      kModes .. +16    four values of MXCSR
//   kCounters ..     the counters of loops                  kSaved .. +512    for fxsave                        kHost            the address of a host function
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::x64test {

inline constexpr int kFixed = 1024, kModes = 1280, kHost = 1296, kSaved = 1536, kCounters = 2048, kBlockBytes = 8192, kBlockMiddle = 2048;
enum : unsigned { kAx, kCx, kDx, kBx, kSp, kBp, kSi, kDi };

struct Random {
    uint64_t state;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state * 0x2545F4914F6CDD1Dull; }
    unsigned below(unsigned n) { return unsigned((next() >> 32) * n >> 32); }
    bool one_in(unsigned n) { return below(n) == 0; }
    template <class T, size_t N> T any(const T (&list)[N]) { return list[below(unsigned(N))]; }
};

}  // namespace nue::x64test
