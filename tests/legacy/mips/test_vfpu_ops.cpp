// The operations of the PSP's vector unit by themselves (ops/vfpu_*.hpp): where a register's numbers are, against the names of the registers; numbers, half floats, colours and constants worked out by hand; the dot
// product's own rounding; the functions of a single number against the mathematics, and at their edges against what is known of the console. test_vfpu looks at the instructions made of all this.
#include "nue_legacy/mips/ops/vfpu.hpp"

#include "nue_test.h"

#include <cmath>
#include <string>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::ops::vfpu;

namespace {
constexpr uint32_t kMinus = kSign;
uint32_t f(double v) { return bits(float(v)); }
Lanes words(uint32_t x, uint32_t y = 0, uint32_t z = 0, uint32_t w = 0) { return Lanes{number(x), number(y), number(z), number(w)}; }
bool equal(Lanes got, uint32_t x, uint32_t y, uint32_t z, uint32_t w) {
    const uint32_t wanted[4] = {x, y, z, w};
    bool same = true;
    for (unsigned i = 0; i < 4; ++i) same = same && bits(got[i]) == wanted[i];
    if (!same) std::printf("  %08x %08x %08x %08x instead of %08x %08x %08x %08x\n", bits(got[0]), bits(got[1]), bits(got[2]), bits(got[3]), x, y, z, w);
    return same;
}

// The numbers that a register has by its name: S213 is one of them, C213 goes down from there, R213 to the right. The digits are matrix, column, row.
void numbers_of(const std::string& name, unsigned n, unsigned out[4]) {
    unsigned column = unsigned(name[2] - '0'), row = unsigned(name[3] - '0');
    for (unsigned i = 0; i < n; ++i) {
        out[i] = unsigned(name[1] - '0') * 16 + column * 4 + row;
        if (name[0] == 'C' || name[0] == 'M') row = (row + 1) % 4;
        else column = (column + 1) % 4;
    }
}
}  // namespace

// The first registers of each size, as the pictures of ghidra-allegrex name them (data/languages/allegrexVfpuBase.sinc, Apache-2.0); rows of four numbers, 32 apart. The other matrices follow with 4 more for each.
TEST_CASE(register_names) {
    const struct { unsigned n; const char* names[16]; } tables[] = {
        {1, {"S000", "S010", "S020", "S030", "S001", "S011", "S021", "S031", "S002", "S012", "S022", "S032", "S003", "S013", "S023", "S033"}},
        {2, {"C000", "C010", "C020", "C030", "R000", "R001", "R002", "R003", "C002", "C012", "C022", "C032", "R020", "R021", "R022", "R023"}},
        {3, {"C000", "C010", "C020", "C030", "R000", "R001", "R002", "R003", "C001", "C011", "C021", "C031", "R010", "R011", "R012", "R013"}},
        {4, {"C000", "C010", "C020", "C030", "R000", "R001", "R002", "R003", "C002", "C012", "C022", "C032", "R020", "R021", "R022", "R023"}}};
    for (const auto& t : tables) for (unsigned matrix = 0; matrix < 8; ++matrix) for (unsigned k = 0; k < 16; ++k) {
        std::string name = t.names[k];
        name[1] = char('0' + matrix);
        const unsigned reg = k / 4 * 32 + matrix * 4 + k % 4;
        unsigned wanted[4] = {};
        numbers_of(name, t.n, wanted);
        const Elements got = elements(reg, t.n);
        for (unsigned i = 0; i < t.n; ++i) CHECK_EQ(unsigned(got.e[i]), wanted[i]);
    }
    // Some of them written out: a column, a row, a triple that begins in the second place, a quad that goes round
    const auto are = [](unsigned reg, unsigned n, unsigned a, unsigned b, unsigned c, unsigned d) {
        const Elements e = elements(reg, n);
        const unsigned wanted[4] = {a, b, c, d};
        for (unsigned i = 0; i < n; ++i) CHECK_EQ(unsigned(e.e[i]), wanted[i]);
    };
    are(0x05, 4, 20, 21, 22, 23);                                                         // C110
    are(0x25, 4, 17, 21, 25, 29);                                                         // R101
    are(0x45, 3, 21, 22, 23, 0);                                                          // C111
    are(0x65, 3, 21, 25, 29, 0);                                                          // R111
    are(0x45, 2, 22, 23, 0, 0);                                                           // C112
    are(0x45, 4, 22, 23, 20, 21);                                                         // C112 as a quad
    are(0x7F, 1, 127, 0, 0, 0);                                                           // S733
}

// Matrices: M000 has columns, E000 rows; 3x3 can begin in four places, 2x2 too.
TEST_CASE(matrix_names) {
    const struct { unsigned reg, n; const char* vectors[4]; } rows[] = {
        {0x00, 4, {"C000", "C010", "C020", "C030"}}, {0x20, 4, {"R000", "R001", "R002", "R003"}}, {0x2C, 4, {"R300", "R301", "R302", "R303"}}, {0x00, 3, {"C000", "C010", "C020"}},
        {0x01, 3, {"C010", "C020", "C030"}}, {0x40, 3, {"C001", "C011", "C021"}}, {0x41, 3, {"C011", "C021", "C031"}}, {0x61, 3, {"R011", "R012", "R013"}}, {0x02, 2, {"C020", "C030"}},
        {0x42, 2, {"C022", "C032"}}, {0x62, 2, {"R022", "R023"}}, {0x5E, 2, {"C722", "C732"}}, {0x03, 4, {"C030", "C000", "C010", "C020"}}};
    AllegrexContext ctx = {};
    for (unsigned k = 0; k < 128; ++k) ctx.v[k] = float(k);
    for (const auto& r : rows) {
        const Matrix m = get_matrix(ctx, r.reg, r.n);
        for (unsigned k = 0; k < r.n; ++k) {
            unsigned wanted[4] = {};
            numbers_of(r.vectors[k], r.n, wanted);
            const Elements e = elements(vector_of(r.reg, k), r.n);
            for (unsigned i = 0; i < r.n; ++i) {
                CHECK_EQ(unsigned(e.e[i]), wanted[i]);
                CHECK(m.v[k][i] == float(wanted[i]));
            }
        }
    }
    CHECK_EQ(lane_of(0x25, 0x24, 4), 4u);                                                 // S111 is not in R100, S110 is its second number
    CHECK_EQ(lane_of(0x05, 0x24, 4), 1u);
    CHECK_EQ(lane_of(0x65, 0x45, 3), 2u);                                                 // S113 in C111
}

TEST_CASE(reading_and_writing) {
    AllegrexContext ctx = {};
    for (unsigned k = 0; k < 128; ++k) ctx.v[k] = float(k);
    CHECK(equal(get(ctx, 7), f(7), 0, 0, 0));
    CHECK(equal(get(ctx, 7, 3), f(7), f(3), 0, 0));
    CHECK(equal(get(ctx, 16, 17, 18, 19), f(16), f(17), f(18), f(19)));
    CHECK(equal(get(ctx, 16, 20, 24, 28), f(16), f(20), f(24), f(28)));
    const Lanes v = {-1, -2, -3, -4};
    put(ctx, {v, 0}, 0, 1, 2, 3);
    put(ctx, {v, 5}, 8, 9, 10, 11);
    put(ctx, {v, 0}, 32, 36, 40, 44);
    put(ctx, {v, 2}, 50, 51);
    put(ctx, {v, 1}, 60);
    CHECK(equal(get(ctx, 0, 1, 2, 3), f(-1), f(-2), f(-3), f(-4)));
    CHECK(equal(get(ctx, 8, 9, 10, 11), f(8), f(-2), f(10), f(-4)));
    CHECK(equal(get(ctx, 32, 36, 40, 44), f(-1), f(-2), f(-3), f(-4)));
    CHECK(equal(get(ctx, 50, 51, 60, 33), f(-1), f(51), f(60), f(33)));
    put_register(ctx, {v, 8}, 0x24, 4);                                                   // R100 but its last number
    CHECK(equal(get_register(ctx, 0x24, 4), f(-1), f(-2), f(-3), f(28)));
}

TEST_CASE(prefixes) {
    const Lanes v = {1, -2, 3, -4};
    CHECK(equal(source(v, 4, 0x1B), f(-4), f(3), f(-2), f(1)));                           // the other way round
    CHECK(equal(source(v, 4, 0xF0FE4), f(-1), f(-2), f(-3), f(-4)));                      // -|v|
    CHECK(equal(source(v, 4, 0x0F0E4), 0, f(1), f(2), f(0.5)));
    CHECK(equal(source(v, 4, 0x8FFE4), f(3), 0x3EAAAAAB, f(0.25), 0xBE2AAAAB));           // the other constants, the last one negated
    CHECK(equal(source(v, 2, 0x0004E), 0, 0, 0, 0));                                      // z and w of a pair
    CHECK_EQ(beyond(2, 0x4E), 3u);
    CHECK_EQ(beyond(2, 0x34E), 3u);
    CHECK_EQ(beyond(2, 0x104E), 2u);                                                      // the first one is a constant
    CHECK_EQ(beyond(4, 0xFF), 0u);
    const Lanes wide = {-3, -0.5f, 0.5f, 3};
    CHECK(equal(finish(wide, 4, 0x55).d, 0, 0, f(0.5), f(1)));
    CHECK(equal(finish(wide, 4, 0xFF).d, f(-1), f(-0.5), f(0.5), f(1)));
    CHECK_EQ(finish(wide, 4, 0xA55).keep, 10u);
    CHECK(equal(finish(words(kMinus, 0x7F800001, 0xFFC00000, kInfinity), 4, 0x55).d, 0, 0x7F800001, 0xFFC00000, f(1)));      // -0 becomes 0, a NaN stays what it is
    CHECK(equal(finish(words(kMinus, 0x7F800001, 0xFFC00000, kSign | kInfinity), 4, 0xFF).d, kMinus, 0x7F800001, 0xFFC00000, f(-1)));
    CHECK_EQ(for_last_lane(0x103, 4), 0x8C0u);
    CHECK_EQ(for_last_lane(0xEFC, 3), 0u);
}

TEST_CASE(sums_products_quotients) {
    const uint32_t inf = kInfinity, small = 0x007FFFFF, least = 0x00800000;
    const struct { char symbol; uint32_t a, b, result; } rows[] = {
        {'+', f(1), f(2), f(3)}, {'+', f(1), 0x33800000, f(1)}, {'+', 0x3F800001, 0x33800000, 0x3F800002},              // from the middle to the even number
        {'+', small, small, 0}, {'+', small | kSign, 0, 0}, {'+', small, f(1), f(1)}, {'+', least, least | kSign, 0}, {'+', 0x00C00000, 0x80800000, 0}, {'+', 0x80C00000, 0x00800000, kSign},
        {'+', kSign, kSign, kSign}, {'+', inf, f(1), inf}, {'+', inf, inf | kSign, kNan}, {'+', 0xFFC12345, f(1), kSign | kNan}, {'+', f(1), 0x7FC12345, kNan}, {'+', 0x7F7FFFFF, 0x7F7FFFFF, inf},
        {'-', f(1), f(2), f(-1)}, {'-', inf, inf, kNan}, {'-', f(1), 0xFFC00000, kSign | kNan}, {'-', f(5), f(5), 0},
        {'*', f(3), f(-4), f(-12)}, {'*', small, f(1e30), 0}, {'*', small | kSign, f(1e30), kSign}, {'*', least, f(0.5), 0}, {'*', least | kSign, f(0.5), kSign}, {'*', inf, small, kNan},
        {'*', inf, 0x80000000, kSign | kNan}, {'*', 0x7FC00000, f(-1), kSign | kNan}, {'*', 0x7FC00000, 0xFFC00000, kSign | kNan}, {'*', f(1e30), f(-1e30), inf | kSign},
        {'*', 0x00FFFFFF, f(0.5), 0},                                                                                      // 2^-126 less a quarter of the last digit: the host would round it up
        {'*', 0x3F800001, 0x3F800001, 0x3F800002}, {'/', f(1), f(3), 0x3EAAAAAB}, {'/', f(1), 0, inf}, {'/', f(-1), small, inf | kSign}, {'/', 0, small, kNan}, {'/', inf, inf | kSign, kSign | kNan},
        {'/', f(5), inf | kSign, kSign}, {'/', least, f(2), 0}, {'/', small, f(1e-30), 0}, {'/', 0x00FFFFFF, f(2), 0}, {'/', f(7), f(2), f(3.5)}};
    for (const auto& r : rows) for (unsigned lane = 0; lane < 4; ++lane) {
        Lanes a = {1, 1, 1, 1}, b = {2, 2, 2, 2};
        a[lane] = number(r.a);
        b[lane] = number(r.b);
        const Lanes d = r.symbol == '+' ? sum(a, b) : r.symbol == '-' ? difference(a, b) : r.symbol == '*' ? product(a, b) : quotient(a, b);
        if (bits(d[lane]) != r.result) std::printf("  %08x %c %08x: %08x instead of %08x\n", r.a, r.symbol, r.b, bits(d[lane]), r.result);
        CHECK_EQ(bits(d[lane]), r.result);
        const float other = r.symbol == '+' ? 3.0f : r.symbol == '-' ? -1.0f : r.symbol == '*' ? 2.0f : 0.5f;
        for (unsigned k = 0; k < 4; ++k) if (k != lane) CHECK(d[k] == other);
    }
}

TEST_CASE(order_of_numbers) {
    // From the smallest to the largest
    const uint32_t line[] = {0xFFFFFFFF, 0xFF800001, 0xFF800000, 0xFF7FFFFF, f(-1), 0x80800000, 0, 0x00800000, f(1), 0x7F7FFFFF, 0x7F800000, 0x7F800001, 0x7FFFFFFF};
    const unsigned count = sizeof line / sizeof line[0];
    for (unsigned i = 0; i < count; ++i) for (unsigned k = 0; k < count; ++k) {
        CHECK_EQ(bits(smaller(words(line[i]), words(line[k]))[0]), line[i < k ? i : k]);
        CHECK_EQ(bits(larger(words(line[i]), words(line[k]))[0]), line[i > k ? i : k]);
        CHECK_EQ(bits(vscmp(1, words(line[i]), words(line[k])).d[0]), i < k ? f(-1) : i > k ? f(1) : 0u);
    }
    // What counts as 0 is equal to every other 0, and then the second operand comes out
    for (const uint32_t a : {0x00000000u, 0x80000000u, 0x007FFFFFu, 0x80000001u}) for (const uint32_t b : {0x00000000u, 0x80000000u, 0x00000001u, 0x807FFFFFu}) {
        CHECK_EQ(bits(smaller(words(a), words(b))[0]), b);
        CHECK_EQ(bits(larger(words(a), words(b))[0]), b);
    }
}

TEST_CASE(dot_products) {
    CHECK_EQ(bits(dot(Lanes{1, 2, 3, 4}, Lanes{5, 6, 7, 8})), f(70));
    CHECK_EQ(bits(dot(Lanes{1, 0, 0, 0}, Lanes{0, 1, 1, 1})), 0u);
    CHECK_EQ(bits(dot(Lanes{3, 0, 0, 0}, Lanes{-7, 0, 0, 0})), f(-21));
    CHECK_EQ(bits(dot(Lanes{1, 1, 0, 0}, Lanes{1, -1, 0, 0})), 0u);
    // Two halves of the last digit: a chain of sums would round each of them away, here they are added up first
    CHECK_EQ(bits(dot(words(f(1), f(1), f(1), 0), words(f(1), 0x33800000, 0x33800000, 0))), 0x3F800001u);
    CHECK_EQ(bits(dot(words(f(1), f(1), 0, 0), words(f(1), 0xB2800000, 0, 0))), f(1));     // - 2^-26: its place is there, but not its digit
    CHECK_EQ(bits(dot(words(f(1), f(1), 0, 0), words(f(1), 0xB3000000, 0, 0))), 0x3F7FFFFEu);          // - 2^-25: 0.99999997 has 25 digits, the last is cut off before rounding
    CHECK_EQ(bits(dot(words(f(1), f(1), 0, 0), words(f(1), 0xB3800000, 0, 0))), 0x3F7FFFFEu);          // - 2^-24
    CHECK_EQ(bits(dot(words(f(1e30), f(1e-30), 0, 0), words(f(1e-30), f(1e30), 0, 0))), f(2));
    CHECK_EQ(bits(dot(words(0x007FFFFF, f(1), 0, 0), words(f(1e38), f(2), 0, 0))), f(2));             // a number without its leading 1 is 0
    CHECK_EQ(bits(dot(words(f(1e-30), 0, 0, 0), words(f(1e-30), 0, 0, 0))), 0u);
    CHECK_EQ(bits(dot(words(f(-1e-30), 0, 0, 0), words(f(1e-30), 0, 0, 0))), kSign);
    CHECK_EQ(bits(dot(words(f(1e30), 0, 0, 0), words(f(-1e30), 0, 0, 0))), kSign | kInfinity);
    CHECK_EQ(bits(dot(words(kInfinity, f(1), 0, 0), words(f(2), f(-9), 0, 0))), kInfinity);
    CHECK_EQ(bits(dot(words(kInfinity, kInfinity, 0, 0), words(f(2), f(-9), 0, 0))), kNan);
    CHECK_EQ(bits(dot(words(kInfinity, 0, 0, 0), words(0, 0, 0, 0))), kNan);
    CHECK_EQ(bits(dot(words(0, 0, 0, 0xFFC12345), words(0, 0, 0, 0))), kNan);
    // The mode of coprocessor 1 makes no difference
    for (uint32_t mode = 1; mode < 4; ++mode) {
        set_float_modes(mode);
        const uint32_t down = bits(dot(Lanes{1, 1, 1, 1}, words(f(1), f(1), f(1), 0x34000000))), up = bits(dot(Lanes{1, 1, 1, 1}, words(f(1), f(1), f(1), 0x34C00000)));
        set_float_modes(0);
        CHECK_EQ(down, f(3));                                                                            // 3 + 2^-23 and 3 + 3 * 2^-23 lie in the middle: to the even number
        CHECK_EQ(up, 0x40400002u);
    }
}

// ---------------------------------------------------------------------------------------------------- functions
static float function(uint32_t (*f)(uint32_t), float v) { return number(f(bits(v))); }

// Against the mathematics: how far a result is from the function, in steps of 22 bits. The console's own are up to one step off, and so are these.
TEST_CASE(functions_against_the_mathematics) {
    const auto steps = [](double got, double exact) { return std::fabs(got - exact) / std::ldexp(1.0, std::ilogb(exact) - 21); };
    double worst[4] = {}, sine = 0, cosine = 0, arcsine = 0, logarithm = 0;
    uint32_t state = 1;
    for (unsigned k = 0; k < 40000; ++k) {
        state = state * 1664525u + 1013904223u;
        const float v = number((64 + (state >> 9) % 126) << 23 | (state * 2654435761u >> 9));           // from 2^-63 to 2^62
        worst[0] = std::fmax(worst[0], steps(function(rcp_bits, v), 1.0 / double(v)));
        worst[1] = std::fmax(worst[1], steps(function(sqrt_bits, v), std::sqrt(double(v))));
        worst[2] = std::fmax(worst[2], steps(function(rsq_bits, v), 1 / std::sqrt(double(v))));
        const float power = float(int32_t(state) * 0x1p-25);                                            // -64 to 64
        worst[3] = std::fmax(worst[3], steps(function(exp2_bits, power), std::exp2(double(power))));
        const float angle = float(int32_t(state) * 0x1p-28);                                            // -8 to 8 quarter turns
        sine = std::fmax(sine, std::fabs(function(sin_bits, angle) - std::sin(double(angle) * 1.5707963267948966)));
        cosine = std::fmax(cosine, std::fabs(function(cos_bits, angle) - std::cos(double(angle) * 1.5707963267948966)));
        const float side = float(int32_t(state) * 0x1p-31 * 0.94);
        arcsine = std::fmax(arcsine, std::fabs(function(asin_bits, side) - std::asin(double(side)) / 1.5707963267948966));
        const int exponent = std::ilogb(v);
        const double step = exponent < 0 ? 0x1p-15 : std::ldexp(1.0, -22 + (exponent < 2 ? 0 : std::ilogb(double(exponent))));
        logarithm = std::fmax(logarithm, std::fabs(function(log2_bits, v) - std::log2(double(v))) / step);
        // Nothing has more than 22 bits, and the two that divide the circle differ by a quarter turn
        for (const uint32_t b : {rcp_bits(bits(v)), sqrt_bits(bits(v)), rsq_bits(bits(v)), exp2_bits(bits(power))}) CHECK_EQ(b & 3, 0u);
        CHECK_EQ(sin_bits(bits(-angle)), sin_bits(bits(angle)) ^ kSign);
        CHECK_EQ(cos_bits(bits(-angle)), cos_bits(bits(angle)));
    }
    for (const double w : worst) CHECK(w < 2.5);                                                        // cut off instead of rounded, and vexp2 takes one of 2^-23 off a negative number
    CHECK(sine < 6e-7);
    CHECK(cosine < 6e-7);
    CHECK(arcsine < 1.5e-4);                                                                             // worst at the end, see below
    CHECK(logarithm < 2.5);
    std::printf("  steps of 22 bits: reciprocal %.2f, root %.2f, reciprocal root %.2f, power %.2f; sine %.2g, cosine %.2g, arcsine %.2g; logarithm %.2f of its steps\n", worst[0], worst[1], worst[2], worst[3], sine, cosine,
                arcsine, logarithm);
}

TEST_CASE(functions_at_their_edges) {
    const uint32_t inf = kInfinity, small = 0x007FFFFF, nan = 0x7FC12345;
    using Function = uint32_t (*)(uint32_t);
    const struct { const char* name; Function function; uint32_t v, result; } rows[] = {
        {"rcp", rcp_bits, 0, inf}, {"rcp", rcp_bits, kSign | small, kSign | inf}, {"rcp", rcp_bits, inf, 0}, {"rcp", rcp_bits, kSign | inf, kSign}, {"rcp", rcp_bits, kSign | nan, kSign | kNan},
        {"rcp", rcp_bits, 0x7E800000, 0x00800000}, {"rcp", rcp_bits, 0x7E800001, 0}, {"rcp", rcp_bits, 0x00800000, 0x7E800000}, {"rcp", rcp_bits, f(-4), f(-0.25)}, {"rcp", rcp_bits, f(3), 0x3EAAAAA8},
        {"rsq", rsq_bits, 0, inf}, {"rsq", rsq_bits, kSign, kSign | inf}, {"rsq", rsq_bits, f(-1), kSign | kNan}, {"rsq", rsq_bits, inf, 0}, {"rsq", rsq_bits, nan, kNan}, {"rsq", rsq_bits, f(0.25), f(2)},
        {"sqrt", sqrt_bits, kSign, 0}, {"sqrt", sqrt_bits, small, 0}, {"sqrt", sqrt_bits, f(-4), kNan}, {"sqrt", sqrt_bits, inf, inf}, {"sqrt", sqrt_bits, nan, kNan}, {"sqrt", sqrt_bits, f(9), f(3)}, {"sqrt", sqrt_bits, f(2), 0x3FB504F0},
        {"exp2", exp2_bits, 0, f(1)}, {"exp2", exp2_bits, kSign | small, f(1)}, {"exp2", exp2_bits, f(10), f(1024)}, {"exp2", exp2_bits, f(-1), 0x3EFFFFFC}, {"exp2", exp2_bits, f(-126), 0}, {"exp2", exp2_bits, f(-125), 0x00FFFFFC},
        {"exp2", exp2_bits, f(127), 0x7F000000}, {"exp2", exp2_bits, f(128), inf}, {"exp2", exp2_bits, kSign | inf, 0}, {"exp2", exp2_bits, inf, inf}, {"exp2", exp2_bits, kSign | nan, kNan},
        {"log2", log2_bits, 0, kSign | inf}, {"log2", log2_bits, kSign | small, kSign | inf}, {"log2", log2_bits, f(1), 0}, {"log2", log2_bits, f(8), f(3)}, {"log2", log2_bits, f(0.125), f(-3)}, {"log2", log2_bits, f(-1), kNan},
        {"log2", log2_bits, inf, inf}, {"log2", log2_bits, nan, kNan}, {"log2", log2_bits, 0x3F7FFFFF, kSign}, {"log2", log2_bits, 0x7F000000, f(127)}, {"log2", log2_bits, 0x00800000, f(-126)},
        // Whole quarter turns are exact, with these signs of 0; the angle goes round, in a way of its own from 2^32 on; below 2^-23 it is 0
        {"sin", sin_bits, 0, 0}, {"sin", sin_bits, kSign, kSign}, {"sin", sin_bits, f(1), f(1)}, {"sin", sin_bits, f(2), kSign}, {"sin", sin_bits, f(3), f(-1)}, {"sin", sin_bits, f(4), 0}, {"sin", sin_bits, f(-1), f(-1)},
        {"sin", sin_bits, 0x33FFFFFF, 0}, {"sin", sin_bits, f(0.5), 0x3F3504F0}, {"sin", sin_bits, f(8388609), f(1)}, {"sin", sin_bits, f(0x1p32), 0}, {"sin", sin_bits, f(1.5 * 0x1p33), f(-1)}, {"sin", sin_bits, inf, kNan},
        {"sin", sin_bits, kSign | nan, kSign | kNan}, {"cos", cos_bits, 0, f(1)}, {"cos", cos_bits, f(1), kSign}, {"cos", cos_bits, f(2), f(-1)}, {"cos", cos_bits, f(3), 0}, {"cos", cos_bits, f(4), f(1)}, {"cos", cos_bits, f(-1), kSign},
        {"cos", cos_bits, f(0.5), 0x3F3504F0}, {"cos", cos_bits, kSign | inf, kNan}, {"cos", cos_bits, kSign | nan, kNan},
        {"asin", asin_bits, 0, 0}, {"asin", asin_bits, kSign, kSign}, {"asin", asin_bits, f(1), f(1)}, {"asin", asin_bits, f(-1), f(-1)}, {"asin", asin_bits, 0x3F800001, kNan}, {"asin", asin_bits, f(-2), kSign | kNan},
        {"asin", asin_bits, 0x33FFFFFF, 0}, {"asin", asin_bits, kSign | nan, kSign | kNan}};
    for (const auto& r : rows) {
        const uint32_t got = r.function(r.v);
        if (got != r.result) std::printf("  %s(%08x): %08x instead of %08x\n", r.name, r.v, got, r.result);
        CHECK_EQ(got, r.result);
    }
    // The bend that vasin needs near 1 does not fit into its table, on the console either: at 0.995 it is far above the function, and still between its neighbours
    const float near_one = function(asin_bits, 0.995f);
    CHECK(near_one > 0.947f && near_one < 0.951f);
    CHECK(function(asin_bits, 0.99f) < near_one && near_one < function(asin_bits, 0.999f));
    // vlog2 has fewer digits the larger the exponent, and the fewest below 1: whole numbers of 2^-15
    for (const double v : {0.75, 0.3, 0.001, 1e-20}) {
        const double digits = std::ldexp(double(number(log2_bits(f(v)))), 15);
        CHECK(digits == std::floor(digits));
    }
}

TEST_CASE(constants) {
    const double pi = 3.14159265358979323846, e = 2.71828182845904523536;
    const double values[20] = {0, 3.4028234663852886e38, std::sqrt(2), std::sqrt(0.5), 2 / std::sqrt(pi), 2 / pi, 1 / pi, pi / 4, pi / 2, pi, e, 1 / std::log(2), 1 / std::log(10), std::log(2), std::log(10), 2 * pi, pi / 6,
                               std::log10(2), std::log2(10), std::sqrt(3) / 2};
    for (unsigned k = 0; k < 32; ++k) CHECK(equal(vcst(4, k).d, k < 20 ? f(values[k]) : 0, k < 20 ? f(values[k]) : 0, k < 20 ? f(values[k]) : 0, k < 20 ? f(values[k]) : 0));
    for (unsigned column = 0; column < 4; ++column) {
        CHECK(equal(vidt(4, column).d, column == 0 ? kOne : 0, column == 1 ? kOne : 0, column == 2 ? kOne : 0, column == 3 ? kOne : 0));
        CHECK(equal(vidt(2, column).d, column % 2 == 0 ? kOne : 0, column % 2 == 1 ? kOne : 0, 0, 0));
    }
}

TEST_CASE(conversions) {
    const struct { double v; unsigned scale; uint32_t near_, zero, up, down; } whole[] = {
        {2.5, 0, 2, 2, 3, 2}, {3.5, 0, 4, 3, 4, 3}, {-2.5, 0, 0xFFFFFFFE, 0xFFFFFFFE, 0xFFFFFFFE, 0xFFFFFFFD}, {0.25, 1, 0, 0, 1, 0}, {-0.25, 0, 0, 0, 0, 0xFFFFFFFF}, {1, 31, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF},
        {-1, 31, 0x80000000, 0x80000000, 0x80000000, 0x80000000}, {0.75, 23, 0x00600000, 0x00600000, 0x00600000, 0x00600000}, {1e20, 0, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF}, {-1e20, 5, 0x80000000, 0x80000000, 0x80000000, 0x80000000}};
    for (const auto& r : whole) {
        CHECK_EQ(to_whole(float(r.v), r.scale, 0), r.near_);
        CHECK_EQ(to_whole(float(r.v), r.scale, 1), r.zero);
        CHECK_EQ(to_whole(float(r.v), r.scale, 2), r.up);
        CHECK_EQ(to_whole(float(r.v), r.scale, 3), r.down);
    }
    for (unsigned mode = 0; mode < 4; ++mode) CHECK_EQ(to_whole(number(0xFFC00000), 3, mode), 0x7FFFFFFFu);
    CHECK(equal(vi2f(4, 8, words(256, 0xFFFFFF00, 0x7FFFFFFF, 0x80000000)).d, f(1), f(-1), f(8388608), f(-8388608)));

    // Half floats: sign, 5 bits of exponent, 10 of fraction
    const struct { uint32_t half, single; } halves[] = {{0x0000, 0}, {0x8000, kSign}, {0x3C00, f(1)}, {0xC000, f(-2)}, {0x7BFF, f(65504)}, {0x0400, f(0x1p-14)}, {0x3555, f(0.333251953125)}, {0x7C00, kInfinity}, {0xFC01, 0xFF800001}};
    for (const auto& h : halves) {
        CHECK_EQ(half_to_single(h.half), h.single);
        CHECK_EQ(single_to_half(h.single), h.half);
    }
    CHECK_EQ(half_to_single(0x83FF), kSign);                                                             // small ones without a leading 1
    CHECK_EQ(single_to_half(f(0x1p-15)), 0u);
    CHECK_EQ(single_to_half(f(65520)), 0x7BFFu);                                                         // cut off: IEEE would round to infinity
    CHECK_EQ(single_to_half(f(65536)), 0x7C00u);
    CHECK_EQ(single_to_half(0x7FC00000), 0x7C00u);                                                       // the low ten bits of a NaN's fraction are what is left of it
    CHECK(equal(vh2f(2, words(0xC0003C00, 0x7BFF0000)).d, f(1), f(-2), 0, f(65504)));
    CHECK(equal(vf2h(4, Lanes{1, -2, 0, 65504}).d, 0xC0003C00, 0x7BFF0000, 0, 0));

    // Bytes and halves
    CHECK(equal(vuc2ifs(words(0xFF800100)).d, 0, 0x00808080, 0x40404040, 0x7FFFFFFF));
    CHECK(equal(vc2i(words(0xFF800100)).d, 0, 0x01000000, 0x80000000, 0xFF000000));
    CHECK(equal(vus2i(2, words(0xFFFF0001, 0x80000000)).d, 0x00008000, 0x7FFF8000, 0, 0x40000000));
    CHECK(equal(vs2i(2, words(0xFFFF0001, 0x80000000)).d, 0x00010000, 0xFFFF0000, 0, 0x80000000));
    CHECK(equal(vi2uc(words(0x7FFFFFFF, 0x80000000, 0x40000000, 0x00800000)).d, 0x018000FF, 0, 0, 0));
    CHECK(equal(vi2c(words(0x7FFFFFFF, 0x80000000, 0x40000000, 0x01FFFFFF)).d, 0x0140807F, 0, 0, 0));
    CHECK(equal(vi2us(4, words(0x7FFFFFFF, 0x80000000, 0x40000000, 0x00008000)).d, 0x0000FFFF, 0x00018000, 0, 0));
    CHECK(equal(vi2s(4, words(0x7FFFFFFF, 0x80000000, 0x40000000, 0xFFFF7FFF)).d, 0x80007FFF, 0xFFFF4000, 0, 0));
    // Colours, red in the lowest byte: opaque red, half transparent green, blue, white
    const Lanes colours = words(0xFF0000FF, 0x7F00FF00, 0x80FF0000, 0xFFFFFFFF);
    CHECK(equal(vt4444(colours).d, 0x70F0F00F, 0xFFFF8F00, 0, 0));
    CHECK(equal(vt5551(colours).d, 0x03E0801F, 0xFFFFFC00, 0, 0));
    CHECK(equal(vt5650(colours).d, 0x07E0001F, 0xFFFFF800, 0, 0));

    // The parts of a number
    CHECK_EQ(bits(vlgb(Lanes{0.3f, 0, 0, 0}).d[0]), f(-2));
    CHECK_EQ(bits(vlgb(words(0x00000001)).d[0]), kSign | kInfinity);
    CHECK_EQ(bits(vsbz(Lanes{-12, 0, 0, 0}).d[0]), f(1.5));
    CHECK_EQ(bits(vsbn(Lanes{-12, 0, 0, 0}, words(5)).d[0]), f(-48));
    CHECK_EQ(bits(vsbn(words(0), words(5)).d[0]), 0u);
    CHECK_EQ(bits(vwbn(Lanes{5.75f, 0, 0, 0}, 131).d[0]), 0x41800000u + 0x2E0000u);                       // with the exponent of 16: 16 + 5.75
    CHECK_EQ(bits(vwbn(Lanes{21.75f, 0, 0, 0}, 131).d[0]), 0x41800000u + 0x2E0000u);                      // 16 goes over the top: 5.75 is left
}

TEST_CASE(conditions) {
    AllegrexContext ctx = {};
    ctx.vfpu_control[3] = 0x3F;
    vcmp(ctx, 2, 1, Lanes{1, 2, 0, 0}, Lanes{1, 3, 0, 0});                               // equal, not equal: bits 2 and 3 stay as they were
    CHECK_EQ(ctx.vfpu_control[3], 0x1Du);
    vcmp(ctx, 4, 2, Lanes{1, 2, 3, 4}, Lanes{2, 3, 4, 5});
    CHECK_EQ(ctx.vfpu_control[3], 0x3Fu);
    vcmp(ctx, 4, 0, Lanes{1, 2, 3, 4}, Lanes{2, 3, 4, 5});
    CHECK_EQ(ctx.vfpu_control[3], 0u);
    ctx.vfpu_control[3] = 0x05;
    CHECK(equal(vcmov(ctx, 4, true, 6, Lanes{-1, -2, -3, -4}, Lanes{1, 2, 3, 4}).d, f(1), f(-2), f(3), f(-4)));
    CHECK(equal(vcmov(ctx, 4, false, 6, Lanes{-1, -2, -3, -4}, Lanes{1, 2, 3, 4}).d, f(-1), f(2), f(-3), f(4)));
    CHECK(equal(vcmov(ctx, 4, true, 1, Lanes{-1, -2, -3, -4}, Lanes{1, 2, 3, 4}).d, f(-1), f(-2), f(-3), f(-4)));
    CHECK(equal(vsgn(4, words(f(-3), 0x007FFFFF, 0xFFC00000, f(0.1))).d, f(-1), 0, f(-1), f(1)));
    CHECK(equal(vsrt1(Lanes{2, 1, 3, 4}).d, f(1), f(2), f(3), f(4)));
    CHECK(equal(vsrt2(Lanes{4, 1, 3, 2}).d, f(2), f(1), f(3), f(4)));
    CHECK(equal(vsrt3(Lanes{1, 2, 4, 3}).d, f(2), f(1), f(4), f(3)));
    CHECK(equal(vsrt4(Lanes{1, 2, 3, 4}).d, f(4), f(3), f(2), f(1)));
    CHECK(equal(vsrt1(words(kSign, 0, 0, kSign)).d, kSign, kSign, 0, 0));                 // two zeros: the pair ends up with the bits of its first lane
    CHECK(equal(vsrt3(words(kSign, 0, 0, kSign)).d, 0, 0, kSign, kSign));                 // of its second lane
}

// A thread starts with this state, and the numbers are spread as they should be
TEST_CASE(random_numbers) {
    AllegrexContext ctx = {};
    reset_control(ctx);
    CHECK_EQ(ctx.vfpu_control[3], 0x3Fu);
    CHECK_EQ(ctx.vfpu_control[7], 0x7772CEABu);
    CHECK_EQ(ctx.vfpu_control[11], 0x3F800008u);
    unsigned ones[32] = {};
    for (unsigned k = 0; k < 20000; ++k) {
        const uint32_t w = next_random(ctx);
        for (unsigned n = 0; n < 32; ++n) ones[n] += w >> n & 1;
    }
    for (const unsigned n : ones) CHECK(n > 9600 && n < 10400);
    for (unsigned k = 8; k < 16; ++k) CHECK_EQ(ctx.vfpu_control[k] >> 20, 0x3F8u);
    for (unsigned k = 0; k < 200; ++k) {
        const Lanes one = vrnd(ctx, 4, 2).d, two = vrnd(ctx, 4, 3).d;
        for (unsigned i = 0; i < 4; ++i) CHECK(one[i] >= 1 && one[i] < 2 && two[i] >= 2 && two[i] < 4);
    }
}

TEST_MAIN_BEGIN
RUN(register_names);
RUN(matrix_names);
RUN(reading_and_writing);
RUN(prefixes);
RUN(sums_products_quotients);
RUN(order_of_numbers);
RUN(dot_products);
RUN(functions_against_the_mathematics);
RUN(functions_at_their_edges);
RUN(constants);
RUN(conversions);
RUN(conditions);
RUN(random_numbers);
TEST_MAIN_END
