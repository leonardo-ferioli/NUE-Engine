// The helpers of recompiled 64-bit code for integers, called directly: known answers, the corners of the ranges, and each against a slow way of saying the same.
#include "nue_legacy/arm/a64/crc.h"
#include "nue_legacy/arm/a64/integer.h"
#include "nue_test.h"

using namespace nue::legacy::arm;

static const uint64_t kValues[] = {0, 1, 2, 7, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0x100000000, 0x0123456789ABCDEF,
                                   0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0x8000000000000001, 0xFFFFFFFF00000000, 0xFFFFFFFFFFFFFFFE, 0xFFFFFFFFFFFFFFFF};

template <class T, class S, class Wide, class WideSigned> static void flags() {
    static A64Context c;
    for (const uint64_t x : kValues) for (const uint64_t y : kValues) for (uint32_t carry = 0; carry < 2; ++carry) {
        const T a = T(x), b = T(y);
        T r = a64_adds<T>(c, a, b, carry);
        CHECK_EQ(r, T(a + b + carry));
        CHECK(c.n == (S(r) < 0) && c.z == (r == 0) && c.c == (Wide(a) + b + carry != Wide(r)) && c.o == (WideSigned(S(a)) + S(b) + WideSigned(carry) != WideSigned(S(r))));
        r = a64_subs<T>(c, a, b);
        CHECK_EQ(r, T(a - b));
        CHECK(c.n == (S(r) < 0) && c.z == (a == b) && c.c == (a >= b) && c.o == (WideSigned(S(a)) - S(b) != WideSigned(S(r))));
        a64_ands<T>(c, a, b);
        CHECK(c.n == (S(a & b) < 0) && c.z == !(a & b) && !c.c && !c.o);
    }
}
TEST_CASE(flags_of_sums) {
    flags<uint32_t, int32_t, uint64_t, int64_t>();
    flags<uint64_t, int64_t, unsigned __int128, __int128>();
    static A64Context c;
    for (uint32_t v = 0; v < 16; ++v) { a64_set_flags(c, v); CHECK(a64_flags(c) == v && c.n == v >> 3 && c.o == (v & 1)); }
}
TEST_CASE(divisions) {
    CHECK_EQ(a64_udiv(7u, 0u), 0u);
    CHECK_EQ(a64_udiv(~0ull, uint64_t(0)), 0u);
    CHECK_EQ(a64_sdiv(0x80000000u, 0xFFFFFFFFu), 0x80000000u);                      // the most negative number by -1 is itself, and nothing traps
    CHECK_EQ(a64_sdiv(uint64_t(1) << 63, ~uint64_t(0)), uint64_t(1) << 63);
    CHECK_EQ(a64_sdiv(uint32_t(-7), 2u), uint32_t(-3));                             // towards zero
    CHECK_EQ(a64_sdiv(uint64_t(7), uint64_t(-2)), uint64_t(-3));
    CHECK_EQ(a64_sdiv(uint64_t(-7), uint64_t(0)), 0u);
    CHECK_EQ(a64_umulh(~0ull, ~0ull), 0xFFFFFFFFFFFFFFFEu);
    CHECK_EQ(a64_smulh(~0ull, ~0ull), 0u);
    CHECK_EQ(a64_smulh(uint64_t(1) << 63, 2), ~uint64_t(0));
}

template <class T> static void bits() {
    constexpr uint32_t n = sizeof(T) * 8;
    for (const uint64_t x : kValues) {
        const T v = T(x);
        T turned = 0, swapped = 0, halves = 0;
        uint32_t zeros = 0, like_sign = 0;
        for (uint32_t i = 0; i < n; ++i) turned |= T(v >> i & 1) << (n - 1 - i);
        for (uint32_t i = 0; i < sizeof(T); ++i) { swapped |= T(v >> (8 * i) & 0xFF) << (n - 8 - 8 * i); halves |= T(v >> (8 * i) & 0xFF) << (8 * (i ^ 1)); }
        while (zeros < n && !(v >> (n - 1 - zeros) & 1)) ++zeros;
        while (like_sign < n - 1 && (v >> (n - 2 - like_sign) & 1) == v >> (n - 1)) ++like_sign;
        CHECK_EQ(a64_rbit(v), turned);
        CHECK_EQ(a64_rev(v), swapped);
        CHECK_EQ(a64_rev16(v), halves);
        CHECK_EQ(a64_clz(v), T(zeros));
        CHECK_EQ(a64_cls(v), T(like_sign));
        for (uint32_t by = 0; by < 2 * n; ++by) CHECK_EQ(a64_ror(v, by), T(by % n ? v >> by % n | v << (n - by % n) : v));
    }
}
TEST_CASE(bits_and_bytes) {
    bits<uint32_t>();
    bits<uint64_t>();
    CHECK_EQ(a64_rev32(0x0123456789ABCDEF), 0x67452301EFCDAB89u);
}

// The check value of both polynomials: the checksum of "123456789", with the inversions that the instruction leaves to the program.
static uint32_t slow(uint32_t crc, uint32_t polynomial, const uint8_t* p, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) { crc ^= p[i]; for (int k = 0; k < 8; ++k) crc = crc >> 1 ^ (crc & 1 ? polynomial : 0); }
    return crc;
}
TEST_CASE(checksums) {
    static const uint8_t kText[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', 0, 0xFF, 0x80, 1, 2, 3, 4};
    uint32_t a = ~0u, b = ~0u;
    for (uint32_t i = 0; i < 9; ++i) { a = a64_crc32(a, kText[i]); b = a64_crc32c(b, kText[i]); }
    CHECK_EQ(~a, 0xCBF43926u);
    CHECK_EQ(~b, 0xE3069283u);
    uint64_t eight;
    std::memcpy(&eight, kText, 8);
    CHECK_EQ(~a64_crc32(a64_crc32(~0u, eight), kText[8]), 0xCBF43926u);
    CHECK_EQ(~a64_crc32c(a64_crc32c(~0u, eight), kText[8]), 0xE3069283u);
    for (const uint64_t start : kValues) for (uint32_t at = 0; at < 8; ++at) {
        const uint32_t crc = uint32_t(start) ^ uint32_t(start >> 32);
        uint16_t h;
        uint32_t w;
        uint64_t x;
        std::memcpy(&h, kText + at, 2);
        std::memcpy(&w, kText + at, 4);
        std::memcpy(&x, kText + at, 8);
        CHECK_EQ(a64_crc32(crc, h), slow(crc, 0xEDB88320, kText + at, 2));
        CHECK_EQ(a64_crc32(crc, w), slow(crc, 0xEDB88320, kText + at, 4));
        CHECK_EQ(a64_crc32(crc, x), slow(crc, 0xEDB88320, kText + at, 8));
        CHECK_EQ(a64_crc32c(crc, h), slow(crc, 0x82F63B78, kText + at, 2));
        CHECK_EQ(a64_crc32c(crc, w), slow(crc, 0x82F63B78, kText + at, 4));
        CHECK_EQ(a64_crc32c(crc, x), slow(crc, 0x82F63B78, kText + at, 8));
    }
}

TEST_MAIN_BEGIN
RUN(flags_of_sums);
RUN(divisions);
RUN(bits_and_bytes);
RUN(checksums);
TEST_MAIN_END
