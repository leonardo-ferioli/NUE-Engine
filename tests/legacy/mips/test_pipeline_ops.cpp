// ops/integer.hpp and ops/unaligned.hpp called directly, as the interpreter calls them: on registers of every width, against a definition written another way.
#include "nue_legacy/mips/ops/integer.hpp"
#include "nue_legacy/mips/ops/unaligned.hpp"
#include "nue_test.h"

#include <cstring>

using namespace nue::legacy::mips;
namespace integer = nue::legacy::mips::ops::integer;
namespace unaligned = nue::legacy::mips::ops::unaligned;

TEST_CASE(overflow) {
    const int32_t numbers[] = {0, 1, -1, 2, -2, 0x7FFFFFFF, 0x7FFFFFFE, int32_t(0x80000000), int32_t(0x80000001), 0x40000000, -0x40000000};
    for (const int32_t a : numbers) for (const int32_t b : numbers) {
        const int64_t sum = int64_t(a) + b, difference = int64_t(a) - b;
        CHECK_EQ(integer::add_overflows(uint32_t(a), uint32_t(b)), sum != int32_t(sum));
        CHECK_EQ(integer::sub_overflows(uint32_t(a), uint32_t(b)), difference != int32_t(difference));
        // The same numbers at the top of 64 bits
        CHECK_EQ(integer::add_overflows(uint64_t(uint32_t(a)) << 32, uint64_t(uint32_t(b)) << 32), sum != int32_t(sum));
        CHECK_EQ(integer::sub_overflows(uint64_t(uint32_t(a)) << 32, uint64_t(uint32_t(b)) << 32), difference != int32_t(difference));
    }
}

TEST_CASE(halves_of_wide_registers) {
    Reg128 hi, lo;
    hi.u64[1] = 111;
    lo.u64[1] = 222;
    integer::mult(hi, lo, 0xFFFFFFFF, 2);
    CHECK(hi.u64[0] == ~uint64_t(0) && lo.u64[0] == 0xFFFFFFFFFFFFFFFEull);
    integer::divu(hi, lo, 0xFFFFFFFF, 0x10);
    CHECK(hi.u64[0] == 15 && lo.u64[0] == 0x0FFFFFFF);
    CHECK(hi.u64[1] == 111 && lo.u64[1] == 222);                         // the second pair of the R5900
    Reg32 h, l;
    integer::multu(h, l, 0xFFFFFFFF, 0xFFFFFFFF);
    CHECK(h.u32 == 0xFFFFFFFE && l.u32 == 1);
}

// 64 by 64 bits, by long multiplication in 16-bit digits.
static void long_multiplication(uint64_t a, uint64_t b, uint64_t* high, uint64_t* low) {
    uint32_t digits[8] = {};
    for (int i = 0; i < 4; ++i) {
        uint32_t carry = 0;
        for (int k = 0; k < 4; ++k) {
            const uint32_t t = uint32_t(a >> (16 * i) & 0xFFFF) * uint32_t(b >> (16 * k) & 0xFFFF) + digits[i + k] + carry;
            digits[i + k] = t & 0xFFFF;
            carry = t >> 16;
        }
        digits[i + 4] = carry;
    }
    *low = *high = 0;
    for (int i = 0; i < 4; ++i) { *low |= uint64_t(digits[i]) << (16 * i); *high |= uint64_t(digits[i + 4]) << (16 * i); }
}
TEST_CASE(products_of_64_bits) {
    const uint64_t numbers[] = {0, 1, 3, ~uint64_t(0), uint64_t(1) << 63, 0x7FFFFFFFFFFFFFFFull, 0x0123456789ABCDEFull, 0xFEDCBA9876543210ull, 0x00000000FFFFFFFFull};
    for (const uint64_t a : numbers) for (const uint64_t b : numbers) {
        Reg64 hi, lo;
        uint64_t high, low;
        long_multiplication(a, b, &high, &low);
        integer::dmultu(hi, lo, a, b);
        CHECK(hi.u64 == high && lo.u64 == low);
        // With signs: the product of the magnitudes, negated when the signs differ
        const uint64_t ma = int64_t(a) < 0 ? 0 - a : a, mb = int64_t(b) < 0 ? 0 - b : b;
        long_multiplication(ma, mb, &high, &low);
        if ((int64_t(a) < 0) != (int64_t(b) < 0)) { low = 0 - low; high = ~high + (low == 0); }
        integer::dmult(hi, lo, a, b);
        CHECK(hi.u64 == high && lo.u64 == low);
    }
}

// ---- unaligned: a model in bytes. memory[k] is the byte at address k; the register's bytes, the most significant first.
template <bool Big> static uint64_t number(const uint8_t* bytes, unsigned size) {
    uint64_t v = 0;
    for (unsigned k = 0; k < size; ++k) v |= uint64_t(bytes[k]) << 8 * (Big ? size - 1 - k : k);
    return v;
}
template <bool Big> struct Bytes {
    uint8_t memory[32];
    void fill() { for (unsigned k = 0; k < 32; ++k) memory[k] = uint8_t(0xA0 + 3 * k); }
    // Which bytes of the register (0: the most significant) a left or right access of `size` bytes at `at` moves, and where each lies in memory
    template <class F> static void left(uint32_t at, unsigned size, F&& each) {                       // from `at`, the most significant byte, towards the end of the aligned unit where lower ones are
        for (unsigned k = 0; k < size; ++k) {
            const uint32_t place = Big ? at + k : at - k;
            if (place / size != at / size) break;
            each(k, place);
        }
    }
    template <class F> static void right(uint32_t at, unsigned size, F&& each) {                      // from `at`, the least significant byte, the other way
        for (unsigned k = 0; k < size; ++k) {
            const uint32_t place = Big ? at - k : at + k;
            if (place / size != at / size) break;
            each(size - 1 - k, place);
        }
    }
};
static uint64_t with_byte(uint64_t v, unsigned size, unsigned index, uint8_t b) {                    // index 0: the most significant byte of a number of `size` bytes
    const unsigned shift = 8 * (size - 1 - index);
    return (v & ~(uint64_t(0xFF) << shift)) | uint64_t(b) << shift;
}

template <bool Big> static void check_order() {
    Bytes<Big> m;
    m.fill();
    const auto store = [&m](uint32_t to, auto v) {                       // what the guest's store does with a whole number
        CHECK_EQ(to % sizeof v, 0u);
        for (unsigned k = 0; k < sizeof v; ++k) m.memory[to + k] = uint8_t(uint64_t(v) >> 8 * (Big ? sizeof v - 1 - k : k));
    };
    for (uint32_t at = 8; at < 16; ++at) {
        const uint64_t word = number<Big>(m.memory + (at & ~3u), 4), doubleword = number<Big>(m.memory + (at & ~7u), 8);
        const uint64_t before = 0x1122334455667788ull;
        // 32 bits, in registers of 32 and 64
        uint64_t left = uint32_t(before), right = uint32_t(before);
        unsigned moved = 0;
        Bytes<Big>::left(at, 4, [&](unsigned index, uint32_t place) { left = with_byte(left, 4, index, m.memory[place]); });
        Bytes<Big>::right(at, 4, [&](unsigned index, uint32_t place) { right = with_byte(right, 4, index, m.memory[place]); ++moved; });
        Reg32 narrow;
        set32(narrow, uint32_t(before));
        unaligned::lwl<Big>(narrow, uint32_t(word), at);
        CHECK(narrow.u32 == left);
        set32(narrow, uint32_t(before));
        unaligned::lwr<Big>(narrow, uint32_t(word), at);
        CHECK(narrow.u32 == right);
        Reg64 wide;
        set64(wide, before);
        unaligned::lwl<Big>(wide, uint32_t(word), at);
        CHECK(wide.u64 == uint64_t(int64_t(int32_t(uint32_t(left)))));
        set64(wide, before);
        unaligned::lwr<Big>(wide, uint32_t(word), at);
        CHECK(wide.u64 == (moved == 4 ? uint64_t(int64_t(int32_t(uint32_t(right)))) : (before & 0xFFFFFFFF00000000ull) | right));
        // 64 bits
        left = right = before;
        Bytes<Big>::left(at, 8, [&](unsigned index, uint32_t place) { left = with_byte(left, 8, index, m.memory[place]); });
        Bytes<Big>::right(at, 8, [&](unsigned index, uint32_t place) { right = with_byte(right, 8, index, m.memory[place]); });
        set64(wide, before);
        unaligned::ldl<Big>(wide, doubleword, at);
        CHECK(wide.u64 == left);
        set64(wide, before);
        unaligned::ldr<Big>(wide, doubleword, at);
        CHECK(wide.u64 == right);

        // Stores: the same bytes the other way, and nothing beside them
        const auto stored = [&](unsigned size, bool is_left, auto&& run) {
            m.fill();
            Bytes<Big> expected = m;
            const auto put = [&](unsigned index, uint32_t place) { expected.memory[place] = uint8_t(before >> 8 * (size - 1 - index)); };
            if (is_left) Bytes<Big>::left(at, size, put); else Bytes<Big>::right(at, size, put);
            run();
            CHECK(!std::memcmp(m.memory, expected.memory, sizeof m.memory));
            m.fill();
        };
        stored(4, true, [&] { unaligned::swl<Big>(uint32_t(before), at, store); });
        stored(4, false, [&] { unaligned::swr<Big>(uint32_t(before), at, store); });
        stored(8, true, [&] { unaligned::sdl<Big>(before, at, store); });
        stored(8, false, [&] { unaligned::sdr<Big>(before, at, store); });
    }
}
TEST_CASE(unaligned_little_endian) { check_order<false>(); }
TEST_CASE(unaligned_big_endian) { check_order<true>(); }

TEST_MAIN_BEGIN
RUN(overflow);
RUN(halves_of_wide_registers);
RUN(products_of_64_bits);
RUN(unaligned_little_endian);
RUN(unaligned_big_endian);
TEST_MAIN_END
