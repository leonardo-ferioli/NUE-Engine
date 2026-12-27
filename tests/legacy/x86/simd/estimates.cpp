// rcpps, rcpss, rsqrtps, rsqrtss: the nearest float to the exact value for every significand, whatever the direction of rounding, by exact arithmetic on integers; and the
// operands that are special.
#include "values.hpp"

using namespace simd_test;

namespace {

using u128 = unsigned __int128;                                                              // products and compares only: its division is a library call

// x is X * 2^-23 with X from 2^23 to 2^25, that is 1 <= x < 4, and the result r is R * 2^-24, with R from 2^23 to 2^24.
bool is_reciprocal(uint64_t x, uint64_t r) {                                                 // |2 R X - 2^48| <= X, and a tie there is none
    const int64_t off = int64_t(2 * r * x) - (int64_t(1) << 48);
    return off < int64_t(x) && -off < int64_t(x);
}
bool is_root(uint64_t x, uint64_t r) {                                                       // (2 R - 1)^2 X < 2^73 < (2 R + 1)^2 X
    const u128 one = u128(1) << 73;
    return u128((2 * r - 1) * (2 * r - 1)) * x < one && u128((2 * r + 1) * (2 * r + 1)) * x > one;
}
uint64_t digits(float r) { return r == 1.0f ? uint64_t(1) << 24 : (bits(r) & 0x7FFFFF) | 0x800000; }                     // of 0.5 <= r <= 1, times 2^24
bool from_half_to_one(float r) { return r >= 0.5f && r <= 1.0f; }

// The two questions above say no to the neighbours of the right answer, and yes to it.
TEST_CASE(neighbours) {
    Random random{30};
    for (int n = 0; n < 1000; ++n) {
        const uint64_t x = 0x800001 + random.below(0x7FFFFE), twice = x << random.below(2);
        const uint64_t reciprocal = digits(sse_reciprocal(real(127u << 23 | uint32_t(x & 0x7FFFFF)))), root = digits(sse_reciprocal_root(real((twice > x ? 128u : 127u) << 23 | uint32_t(x & 0x7FFFFF))));
        CHECK(is_reciprocal(x, reciprocal) && !is_reciprocal(x, reciprocal - 1) && !is_reciprocal(x, reciprocal + 1));
        CHECK(is_root(twice, root) && !is_root(twice, root - 1) && !is_root(twice, root + 1));
    }
}
TEST_CASE(every_reciprocal) {
    for (const uint32_t mode : {kNearest, kDown, kUp, kToZero}) {
        uint32_t wrong = 0, first = 0;
        with_mode(mode, [&] {
            for (uint32_t v = 0x3F800000; v < 0x40000000; ++v) {
                const float r = sse_reciprocal(real(v));
                if (!from_half_to_one(r) || !is_reciprocal((v & 0x7FFFFF) | 0x800000, digits(r))) { if (!wrong++) first = v; }
            }
        });
        if (wrong) std::printf("  mxcsr %04x: %u wrong, the first is %08x\n", unsigned(mode), unsigned(wrong), unsigned(first));
        CHECK_EQ(wrong, 0u);
    }
}
TEST_CASE(every_root) {
    for (const uint32_t mode : {kNearest, kDown, kUp, kToZero}) {
        uint32_t wrong = 0, first = 0;
        with_mode(mode, [&] {
            for (uint32_t v = 0x3F800000; v < 0x40800000; ++v) {
                const float r = sse_reciprocal_root(real(v));
                const uint64_t x = uint64_t((v & 0x7FFFFF) | 0x800000) << (v >= 0x40000000 ? 1 : 0);
                if (!from_half_to_one(r) || !is_root(x, digits(r))) { if (!wrong++) first = v; }
            }
        });
        if (wrong) std::printf("  mxcsr %04x: %u wrong, the first is %08x\n", unsigned(mode), unsigned(wrong), unsigned(first));
        CHECK_EQ(wrong, 0u);
    }
}

// The significand of the result does not depend on the exponent.
TEST_CASE(exponents) {
    Random random{8};
    for (int n = 0; n < 100000; ++n) {
        const uint32_t digits = uint32_t(random.next() & 0x7FFFFF), sign = random.below(2) << 31;
        const int e = int(random.below(252)) - 126;                                          // 2^-126 to 2^125
        const uint32_t v = sign | uint32_t(e + 127) << 23 | digits;
        const uint32_t base = bits(sse_reciprocal(real(sign | 127u << 23 | digits)));
        CHECK_EQ(bits(sse_reciprocal(real(v))), base - uint32_t(e) * 0x00800000u);
        const int half = int(random.below(126)) - 63;                                        // times 4^half
        const uint32_t root = (random.below(2) ? 127u : 128u) << 23 | digits;
        CHECK_EQ(bits(sse_reciprocal_root(real(root + uint32_t(2 * half) * 0x00800000u))), bits(sse_reciprocal_root(real(root))) - uint32_t(half) * 0x00800000u);
    }
}

TEST_CASE(special) {
    static constexpr struct { uint32_t v, reciprocal, root; } kRows[] = {
        {0x00000000, 0x7F800000, 0x7F800000}, {0x80000000, 0xFF800000, 0xFF800000},          // 0
        {0x00000001, 0x7F800000, 0x7F800000}, {0x807FFFFF, 0xFF800000, 0xFF800000},          // a denormal is a 0
        {0x00800000, 0x7E800000, 0x5F000000}, {0x80800000, 0xFE800000, 0xFFC00000},          // 2^-126
        {0x7F800000, 0x00000000, 0x00000000}, {0xFF800000, 0x80000000, 0xFFC00000},
        {0x7E800000, 0x00800000, 0x20000000}, {0xFE800000, 0x80800000, 0xFFC00000},          // 2^126: the last with a reciprocal that is not a denormal
        {0x7E800001, 0x00000000, 0x1FFFFFFF}, {0xFF7FFFFF, 0x80000000, 0xFFC00000},
        {0x7FC12345, 0x7FC12345, 0x7FC12345}, {0xFF812345, 0xFFC12345, 0xFFC12345},          // a NaN stays, and becomes quiet
        {0x3F800000, 0x3F800000, 0x3F800000}, {0x40800000, 0x3E800000, 0x3F000000}, {0xBF800000, 0xBF800000, 0xFFC00000}, {0x40400000, 0x3EAAAAAB, 0x3F13CD3A},
    };
    for (const uint32_t mode : {kNearest, kDown, kUp, kToZero, kFlush}) {
        X86Xmm r = {}, root = {}, one = {}, one_root = {};
        for (const auto& row : kRows) {
            const X86Xmm s = words(0x3F800000, row.v, 0x40000000, row.v), d = words(1, 2, 3, 4);
            with_mode(mode, [&] {
                r = sse_rcpps(s);
                root = sse_rsqrtps(s);
                one = sse_rcpss(d, real(row.v));
                one_root = sse_rsqrtss(d, real(row.v));
            });
            const auto same = [&](uint32_t got, uint32_t want) {
                if (got != want) std::printf("  mxcsr %04x, %08x: %08x, expected %08x\n", unsigned(mode), unsigned(row.v), unsigned(got), unsigned(want));
                CHECK_EQ(got, want);
            };
            for (const int n : {1, 3}) { same(r.u[n], row.reciprocal); same(root.u[n], row.root); }
            same(one.u[0], row.reciprocal);
            same(one_root.u[0], row.root);
            CHECK(r.u[0] == 0x3F800000 && r.u[2] == 0x3F000000 && root.u[0] == 0x3F800000 && root.u[2] == 0x3F3504F3);
            CHECK(one.u[1] == 2 && one.u[2] == 3 && one.u[3] == 4 && one_root.u[1] == 2 && one_root.u[2] == 3 && one_root.u[3] == 4);
        }
    }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(neighbours);
RUN(every_reciprocal);
RUN(every_root);
RUN(exponents);
RUN(special);
TEST_MAIN_END
