// The operands of the programs of ps3autotests (test_ops_recorded.cpp says what they are): small lists, of which every combination was tried.
#pragma once
#include "reference_cases.hpp"

namespace nue::legacy::cell_spu::test {

inline constexpr uint32_t kIntegers[21] = {0, 1, 2, 3, 4, ~0u, ~1u, ~2u, ~3u, 0x33333, 0xFFFFF0, 0x10000000, 0x12345678, 0x1FFFFFFF, 0x42385722, 0x70000000, 0x72233411, 0x7FFFFFFF, 0x80000000, 0x80000001, 0x8FFFFFFF};
inline constexpr uint32_t kSingles[22] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x3FC00000, 0xBFC00000, 0x3FCCCCCD, 0xBFCCCCCD, 0x3FB33333, 0xBFB33333, 0x40000000,
                               0xC0000000, 0x40800000, 0xCB189680, 0x4B989680, 0xC69C4100, 0x469C4133, 0x00800000, 0x7FFFFFFF, 0x7F800000, 0xFF800000, 0x7FC00000};
inline constexpr uint64_t kReals[22] = {0, 0x8000000000000000, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF8000000000000, 0xBFF8000000000000, 0x3FF999999999999A, 0xBFF999999999999A,
                             0x3FF6666666666666, 0xBFF6666666666666, 0x4000000000000000, 0xC000000000000000, 0x4010000000000000, 0xC16312D00CCCCCCD, 0x417312D000000000, 0xC0D3882000000000,
                             0x40D3882666666666, 0x0010000000000000, 0x7FEFFFFFFFFFFFFF, 0x7FF0000000000000, 0xFFF0000000000000, 0x7FF8000000000000};
// spu_generic takes four words, or two doubles, that follow each other.
inline constexpr uint32_t kSingleRow[20] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x40001062, 0xC0001062, 0x41700000, 0xC1700000, 0x3F800001, 0xBF800001, 0x7FFFFFFF, 0xFFFFFFFF, 0x00800000, 0x80800000, 0x469C4033, 0xC69C4033};
inline constexpr uint64_t kRealRow[20] = {0, 0x8000000000000000, 0x3FF0000000000000, 0xBFF0000000000000, 0x4000020C49BA5E35, 0xC000020C49BA5E35, 0x402E000000000000, 0xC02E000000000000,
                               0x3FF0000000000001, 0xBFF0000000000001, 0x7FEFFFFFFFFFFFFF, 0xFFEFFFFFFFFFFFFF, 0x0010000000000000, 0x8010000000000000, 0x40D3880666666666, 0xC0D3880666666666};

enum Set { kInts, kFloats, kDoubles, kFloatRows, kDoublePairs };
inline size_t size_of(Set s) { return s == kInts ? 21 : s == kFloats || s == kDoubles ? 22 : 16; }
inline SPURegister words(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { SPURegister r; r.u32[3] = a, r.u32[2] = b, r.u32[1] = c, r.u32[0] = d; return r; }
inline SPURegister pair(uint64_t a, uint64_t b) { SPURegister r; r.u64[1] = a, r.u64[0] = b; return r; }
// Operand `place` of `count` is value `n` of its set. The second one is (v, v, 0, 0), the third (v, 0, v, 0), so that all combinations with 0 are there too.
inline SPURegister operand(Set s, size_t n, int place, int count) {
    if (s == kDoubles) return pair(kReals[n], count > 1 && place == count - 1 ? 0 : kReals[n]);
    if (s == kFloatRows) return words(kSingleRow[n], kSingleRow[n + 1], kSingleRow[n + 2], kSingleRow[n + 3]);
    if (s == kDoublePairs) return pair(kRealRow[n], kRealRow[n + 1]);
    const uint32_t v = s == kInts ? kIntegers[n] : kSingles[n];
    return words(v, place == 2 ? 0 : v, place == 1 ? 0 : v, place ? 0 : v);
}

}  // namespace nue::legacy::cell_spu::test
