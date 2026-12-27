// The four instructions of the SH-4 that are not IEEE arithmetic (ops/vector.hpp). The truth here is exact arithmetic, for sums of products done in whole numbers of 64 bits, with the error that the chip's adder makes by its
// construction; values that follow from the definition (quarter turns, permutations, powers of four); and for `fsca` a checksum over all angles, computed by a Python version of the same published model.
#include "nue_legacy/sh/ops/vector.hpp"
#include "nue_test.h"

#include <cmath>
#include <initializer_list>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::ops;

namespace {

constexpr uint32_t kNearest = kFpscrDn, kZero = kFpscrDn | 1;
constexpr uint32_t kOne = 0x3F800000u, kInfinity = 0x7F800000u, kSign = 0x80000000u, kChipNan = 0x7FBFFFFFu, kLargest = 0x7F7FFFFFu;

struct Chance {
    uint32_t state;
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    uint32_t below(uint32_t n) { return (next() >> 7) % n; }
};
uint32_t bits(float v) { return fpu::to_bits(v); }
float number(uint32_t b) { return fpu::to_float(b); }
// A normal number of any size.
uint32_t any_number(Chance& chance) { const uint32_t v = chance.next(); return (v & 0x807FFFFFu) | (1 + chance.below(254)) << 23; }

}  // namespace

TEST_CASE(sines_of_all_angles) {
    // FNV-1a over the 65,536 results, low byte first.
    const struct { uint32_t fpscr; uint64_t sum; } both[] = {{kNearest, 0x35CD9204AABE0CD5ull}, {kZero, 0x6F0F05C94A10D1D9ull}};
    for (const auto& way : both) {
        const uint32_t* const sine = vector::sines(way.fpscr);
        CHECK(vector::sines(way.fpscr | kFpscrSz | kFpscrFr | 0xFFC) == sine);                                          // the other bits of FPSCR have nothing to say
        uint64_t sum = 0xCBF29CE484222325ull;
        double worst = 0;
        unsigned not_opposite = 0;
        for (uint32_t a = 0; a < 65536; ++a) {
            for (unsigned k = 0; k < 4; ++k) sum = (sum ^ (sine[a] >> (8 * k) & 0xFF)) * 0x100000001B3ull;
            worst = std::fmax(worst, std::fabs(double(number(sine[a])) - std::sin(double(a) * (3.14159265358979323846 / 32768.0))));
            const uint32_t other = sine[(a + 0x8000) & 0xFFFF];
            not_opposite += sine[a] ? other != (sine[a] ^ kSign) : other != 0;                                          // half a turn on it is the same with the other sign, and zero has none
        }
        CHECK_EQ(sum, way.sum);
        CHECK(worst < 1.0 / (1 << 22));
        CHECK_EQ(not_opposite, 0u);
    }
}

TEST_CASE(sixteen_points_of_the_turn) {
    // The sines of 0, 22.5, 45 and 67.5 degrees, and of 90 which the chip has a hair below 1: seen when it is not rounded up. The rest are these again.
    const uint32_t nearest[5] = {0, 0x3EC3EF15u, 0x3F3504F3u, 0x3F6C835Eu, kOne}, zero[5] = {0, 0x3EC3EF15u, 0x3F3504F2u, 0x3F6C835Eu, 0x3F7FFFFFu};
    const auto expected = [](const uint32_t* first, uint32_t n) {
        const uint32_t quarter = n / 4 % 4, k = n % 4, v = first[quarter % 2 ? 4 - k : k];
        return v && quarter >= 2 ? v | kSign : v;
    };
    Context ctx;
    for (uint32_t n = 0; n < 16; ++n) for (uint32_t fpscr : {kNearest, kZero}) {
        const uint32_t* const first = fpscr == kZero ? zero : nearest;
        ctx.fpscr = fpscr;
        ctx.fpul = n << 12 | 0xFEDC0000u;
        vector::fsca(ctx, 6);
        CHECK_EQ(ctx.fr[6], expected(first, n));
        CHECK_EQ(ctx.fr[7], expected(first, n + 4));             // the cosine
    }
    CHECK_EQ(vector::sines(kNearest)[0x8000], 0u);               // + 0, not - 0, and not the tiny number that sin(pi) is in a computer
    CHECK_EQ(vector::sines(kZero)[0x8000], 0u);
}

TEST_CASE(sums_of_products_against_exact_ones) {
    // Numbers that are whole multiples of 2^-20 below 16: their products are whole multiples of 2^-40, and the sum of four fits in 64 bits.
    Chance chance{0x0BADF00Du};
    unsigned wrong = 0, wrong_fast = 0;
    double worst = 0;
    Context ctx;
    for (unsigned turn = 0; turn < 40000; ++turn) {
        int64_t m[16], v[4];
        const auto pick = [&] { const int64_t k = int64_t(chance.next() >> (8 + chance.below(18))); return chance.below(2) ? k : -k; };
        for (int64_t& x : m) x = pick();
        for (int64_t& x : v) x = pick();
        const auto single = [](int64_t k) { return bits(float(double(k) / 1048576.0)); };                               // exact: 24 bits at most
        ctx.fpscr = turn & 1 ? kZero : kNearest;
        for (unsigned k = 0; k < 16; ++k) ctx.xf[k] = single(m[k]);
        for (unsigned k = 0; k < 4; ++k) ctx.fr[4 + k] = ctx.fr[8 + k] = single(v[k]);
        ctx.fr[3] = ctx.fr[12] = 0x12345678u;
        vector::ftrv(ctx, 4);
        enter_guest(ctx);
        vector::ftrv_fast(ctx, 8);
        leave_guest(ctx);
        CHECK(ctx.fr[3] == 0x12345678u && ctx.fr[12] == 0x12345678u);
        for (unsigned i = 0; i < 4; ++i) {
            int64_t sum = 0;
            uint32_t greatest = 0;                               // the largest sum of two exponents, as they are in the bits
            for (unsigned k = 0; k < 4; ++k) {
                sum += m[i + 4 * k] * v[k];
                const uint32_t a = ctx.xf[i + 4 * k] >> 23 & 0xFF, b = single(v[k]) >> 23 & 0xFF;
                if (a && b && a + b > greatest) greatest = a + b;
            }
            const double exact = std::ldexp(double(sum), -40);
            const auto last_place = [](uint32_t r) { const int e = int(r >> 23 & 0xFF); return e ? std::ldexp(1.0, e - 150) : 0.0; };
            // Each of the four products has 28 bits and is cut once more when it is moved to the exponent of the largest: less than two units of that register each. Then the sum is rounded once.
            const uint32_t got = ctx.fr[4 + i], fast = ctx.fr[8 + i];
            const double unit = std::ldexp(1.0, int(greatest) - 280), beyond = std::fabs(double(number(got)) - exact) - last_place(got);
            if (beyond > 8 * unit) ++wrong;
            worst = std::fmax(worst, beyond / unit);
            if (std::fabs(double(number(fast)) - exact) > last_place(fast)) ++wrong_fast;
        }
    }
    std::printf("  %.2f units of the adder besides the rounding\n", worst);
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(wrong_fast, 0u);
}

TEST_CASE(matrices_that_only_move_numbers) {
    Chance chance{0xC0FFEE11u};
    Context ctx;
    const unsigned orders[][4] = {{0, 1, 2, 3}, {1, 2, 3, 0}, {3, 2, 1, 0}, {2, 0, 3, 1}};
    for (unsigned turn = 0; turn < 4000; ++turn) {
        const unsigned* const from = orders[turn & 3];
        const uint32_t sign = turn & 4 ? kSign : 0;
        ctx.fpscr = turn & 8 ? kZero : kNearest;
        for (uint32_t& x : ctx.xf) x = 0;
        for (unsigned i = 0; i < 4; ++i) ctx.xf[i + 4 * from[i]] = kOne | sign;                                         // element i of the result is element from[i]: column by column
        uint32_t v[4];
        for (unsigned i = 0; i < 4; ++i) v[i] = ctx.fr[i] = ctx.fr[i + 12] = any_number(chance);
        vector::ftrv(ctx, 0);
        enter_guest(ctx);
        vector::ftrv_fast(ctx, 12);
        leave_guest(ctx);
        for (unsigned i = 0; i < 4; ++i) {
            CHECK_EQ(ctx.fr[i], v[from[i]] ^ sign);
            CHECK_EQ(ctx.fr[i + 12], v[from[i]] ^ sign);
        }
    }
}

TEST_CASE(inner_products) {
    // The chip cuts the two operands differently, so they do not commute: which one is FVn can be seen. Operands and results from the Python version of the model.
    const struct { uint32_t fpscr, m[4], n[4], result, other_way; } rows[] = {
        {kZero, {0x3FAA7D7D, 0x3FC74802, 0xBF9F2195, 0xBFFD8E82}, {0x3F841F44, 0xBFFF956F, 0x3FF97A41, 0xBFF1A54F}, 0xBED5A25A, 0xBED5A259},
        {kNearest, {0x3EE5AD1A, 0xBFCBAF38, 0x407885C0, 0xBFE7984A}, {0x3FF35CBE, 0xC000CD81, 0xBF340473, 0x3FAD8A45}, 0xBF906B01, 0xBF906B00},
        {kZero, {0xBEFD9E5C, 0xC003E8B6, 0x3F02BAD5, 0x3F720E37}, {0x42D7F4A5, 0xC075837C, 0x425C6099, 0x41A13CB7}, 0x3FCE41F0, 0x3FCE41F2},
        {kNearest, {0xBFFE0AF6, 0xBF8364CF, 0xBFB2D5F5, 0xBF8D42CD}, {0xBF9B80FC, 0x3FA36920, 0x3FE1650A, 0xBFD4AA84}, 0x3EF2B22A, 0x3EF2B229},
    };
    Context ctx;
    for (const auto& row : rows) {
        ctx.fpscr = row.fpscr;
        for (unsigned i = 0; i < 4; ++i) { ctx.fr[8 + i] = row.m[i]; ctx.fr[4 + i] = row.n[i]; }
        vector::fipr(ctx, 4, 8);
        CHECK_EQ(ctx.fr[7], row.result);
        CHECK_EQ(ctx.fr[11], row.m[3]);
        ctx.fr[7] = row.n[3];
        vector::fipr(ctx, 8, 4);
        CHECK_EQ(ctx.fr[11], row.other_way);
        ctx.fr[11] = row.m[3];
        enter_guest(ctx);
        vector::fipr_fast(ctx, 4, 8);
        leave_guest(ctx);
        CHECK_NEAR(number(ctx.fr[7]), number(row.result), 1e-6);
    }
}

TEST_CASE(infinities_and_what_is_no_number) {
    const uint32_t two = 0x40000000u, minus = kInfinity | kSign;
    const struct { uint32_t fpscr, m[4], n[4], result, fast; } rows[] = {
        {kZero, {kInfinity, 1, kOne, kOne}, {two, kOne, kOne, kOne}, kInfinity, kInfinity},
        {kZero, {kInfinity, kOne, kOne, kOne}, {0, kOne, kOne, kOne}, kChipNan, kChipNan},                               // infinity * 0
        {kZero, {kInfinity, kInfinity, kOne, kOne}, {kOne, kOne | kSign, kOne, kOne}, kChipNan, kChipNan},               // both signs
        {kZero, {kOne, minus, kOne, kOne}, {kOne, two, kOne, kOne}, minus, minus},
        {kZero, {kSign | kOne, kInfinity, kInfinity, 0}, {kOne, kOne, kOne, 0}, minus, kInfinity},                       // two of one sign: the chip looks at the first product, whatever that is
        {kZero, {0x7FC00000u, kOne, kOne, kOne}, {kOne, kOne, kOne, kOne}, kChipNan, kChipNan},
        {kZero, {0, 0, kSign, 0}, {kSign, kOne, kOne, 0}, 0, 0},                                                         // nothing at all is + 0
        {kZero, {kOne, kOne, 0, 0}, {two, two | kSign, 0, 0}, 0, 0},
        {kZero, {kLargest, kLargest, 0, 0}, {kLargest, kOne, 0, 0}, kLargest, kLargest},                                 // too large, cut off
        {kNearest, {kLargest, kLargest, 0, 0}, {kLargest | kSign, kOne, 0, 0}, minus, minus},
        {kZero, {0x00400000u, 0, 0, kOne}, {two, 0, 0, two}, two, two},                                                  // DN: an operand that is too small is zero
        {kZero, {0x1F800000u, 0, 0, 0}, {0x9F800000u, 0, 0, 0}, kSign, kSign},                                           // 2^-64 * -2^-64: so is a result, with its sign
    };
    Context ctx;
    for (const auto& row : rows) {
        ctx.fpscr = row.fpscr;
        for (unsigned i = 0; i < 4; ++i) { ctx.fr[i] = ctx.fr[8 + i] = row.n[i]; ctx.fr[4 + i] = row.m[i]; }
        vector::fipr(ctx, 0, 4);
        CHECK_EQ(ctx.fr[3], row.result);
        enter_guest(ctx);
        vector::fipr_fast(ctx, 8, 4);
        leave_guest(ctx);
        CHECK_EQ(ctx.fr[11], row.fast);
    }
}

TEST_CASE(one_over_the_square_root) {
    Context ctx;
    const auto root = [&](uint32_t x, uint32_t fpscr) { ctx.fpscr = fpscr; ctx.fr[5] = x; vector::fsrra(ctx, 5); return ctx.fr[5]; };
    for (uint32_t fpscr : {kNearest, kZero}) {
        CHECK_EQ(root(0, fpscr), kInfinity);
        CHECK_EQ(root(kSign, fpscr), kInfinity | kSign);
        CHECK_EQ(root(kOne | kSign, fpscr), kChipNan);
        CHECK_EQ(root(kInfinity, fpscr), 0u);
        CHECK_EQ(root(kInfinity | kSign, fpscr), kChipNan);
        CHECK_EQ(root(0x7FC00000u, fpscr), kChipNan);
        CHECK_EQ(root(0x00000001u, fpscr), kInfinity);           // DN: that is zero
        for (int k = -63; k <= 63; ++k) CHECK_EQ(root(uint32_t(127 + 2 * k) << 23, fpscr), uint32_t(127 - k) << 23);     // powers of four
        Chance chance{0x5EED5EEDu};
        double worst = 0;
        for (unsigned turn = 0; turn < 50000; ++turn) {
            const uint32_t x = any_number(chance) & ~kSign;
            const double exact = 1.0 / std::sqrt(double(number(x)));
            worst = std::fmax(worst, std::fabs(double(number(root(x, fpscr))) - exact) / exact);
        }
        CHECK(worst < 1.0 / (1 << 21));
    }
}

TEST_CASE(whatever_the_host_does) {
    // The model has only whole numbers: neither the host's rounding nor what it does with small numbers changes a bit. And with PR set nothing happens.
    Chance chance{0x71717171u};
    for (unsigned turn = 0; turn < 4000; ++turn) {
        Context a;
        a.fpscr = (chance.next() & 0x0003FFFCu) | (turn & 1) | (turn & 2 ? kFpscrDn : 0);
        a.fpul = chance.next();
        for (uint32_t& x : a.fr) x = chance.below(8) ? any_number(chance) : chance.next();
        for (uint32_t& x : a.xf) x = chance.below(8) ? any_number(chance) : chance.next();
        Context b = a, c = a;
        const auto all = [](Context& x) { vector::ftrv(x, 0); vector::fipr(x, 4, 0); vector::fsrra(x, 9); vector::fsca(x, 12); };
        all(a);
        set_float_modes(turn & 4 ? 0x00040001u : 1u);
        all(b);
        set_float_modes(0);
        CHECK(std::memcmp(a.fr, b.fr, sizeof a.fr) == 0);
        b = c;
        c.fpscr |= kFpscrPr;
        all(c);
        vector::ftrv_fast(c, 0);
        vector::fipr_fast(c, 0, 4);
        CHECK(std::memcmp(b.fr, c.fr, sizeof b.fr) == 0);
    }
}

TEST_MAIN_BEGIN
RUN(sines_of_all_angles);
RUN(sixteen_points_of_the_turn);
RUN(sums_of_products_against_exact_ones);
RUN(matrices_that_only_move_numbers);
RUN(inner_products);
RUN(infinities_and_what_is_no_number);
RUN(one_over_the_square_root);
RUN(whatever_the_host_does);
TEST_MAIN_END
