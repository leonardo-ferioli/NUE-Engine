// Add, subtract, multiply, divide and square root in 24 and 53 bits and the four directions, against arithmetic on integers that keeps every bit; the remainder and
// its friends; the values that are not numbers.
#include "unit.hpp"

#include <algorithm>
#include <cstdlib>

using namespace x87_test;
using u128 = unsigned __int128;

// value = (-1)^negative * (m + something between 0 and 1, if `more`) * 2^e, m not 0. Rounds to `width` bits.
static double rounded(bool negative, u128 m, int e, bool more, int width, unsigned direction) {
    int length = 0;
    for (u128 t = m; t; t >>= 1) ++length;
    const int drop = length - width;
    if (drop > 0) {
        const u128 rest = m & ((u128(1) << drop) - 1), half = u128(1) << (drop - 1);
        m >>= drop;
        e += drop;
        const bool left = rest != 0 || more;
        bool up = false;
        if (direction == 0) up = rest > half || (rest == half && (more || (m & 1)));
        else if (direction == 1) up = left && negative;
        else if (direction == 2) up = left && !negative;
        if (up) ++m;
    } else if (more) {
        std::printf("the reference has too few bits\n");
        std::exit(1);
    }
    const double v = std::ldexp(double(uint64_t(m)), e);
    return negative ? -v : v;
}
struct Whole { bool negative; uint64_t m; int e; };                                         // m * 2^e, m with 53 bits
static Whole whole(double v) {
    int e;
    const double f = std::frexp(std::fabs(v), &e);
    return {std::signbit(v), uint64_t(std::ldexp(f, 53)), e - 53};
}
static double reference(X87Op op, double a, double b, int width, unsigned direction) {
    const Whole x = whole(a), y = whole(b);
    if (op == X87_ADD || op == X87_SUB) {
        const int e = std::min(x.e, y.e);                                                    // the exponents are at most 60 apart
        __int128 s = __int128(x.m) << (x.e - e), t = __int128(y.m) << (y.e - e);
        if (x.negative) s = -s;
        if (y.negative != (op == X87_SUB)) t = -t;
        s += t;
        if (s == 0) return direction == 1 ? -0.0 : 0.0;
        return rounded(s < 0, u128(s < 0 ? -s : s), e, false, width, direction);
    }
    if (op == X87_MUL) return rounded(x.negative != y.negative, u128(x.m) * y.m, x.e + y.e, false, width, direction);
    if (op == X87_DIV) {                                                                    // 64 bits of quotient, one at a time
        uint64_t rest = x.m % y.m;
        u128 q = x.m / y.m;
        for (int n = 0; n < 64; ++n) {
            rest <<= 1;
            q <<= 1;
            if (rest >= y.m) { rest -= y.m; q |= 1; }
        }
        return rounded(x.negative != y.negative, q, x.e - y.e - 64, rest != 0, width, direction);
    }
    const u128 square = u128(x.m) << (x.e & 1 ? 73 : 74);                                   // even exponents; 126 or 127 bits
    const int e = x.e - (x.e & 1 ? 73 : 74);
    u128 root = 0;
    for (int bit = 63; bit >= 0; --bit) {
        const u128 t = root | u128(1) << bit;
        if (t * t <= square) root = t;
    }
    return rounded(false, root, e / 2, root * root != square, width, direction);
}

static void instruction(X86Context& c, X87Op op) {
    switch (op) {
    case X87_ADD: return x87_op<X87_ADD>(c, 0, 1);
    case X87_SUB: return x87_op<X87_SUB>(c, 0, 1);
    case X87_MUL: return x87_op<X87_MUL>(c, 0, 1);
    case X87_DIV: return x87_op<X87_DIV>(c, 0, 1);
    default: return x87_fsqrt(c);
    }
}

static double operand(Random& random) {
    const double v = random.real(-30, 30);
    switch (random.below(4)) {
    case 0: return double(float(v));                                                         // what the title loads
    case 1: return double(int32_t(v));                                                       // integers, which make halves
    case 2: return double(float(v)) * (1 + 0x1p-24);                                        // near the middle of two floats
    default: return v;
    }
}

TEST_CASE(directions) {
    Unit u;
    X86Context& c = u.ctx;
    static constexpr const char* kNames[] = {"add", "mul", "sub", "subr", "div", "divr", "sqrt"};
    Random random{1};
    for (int round = 0; round < 20000; ++round) {
        double a = operand(random), b = operand(random);
        if (a == 0) a = 1;
        if (b == 0) b = 3;
        for (const X87Op op : {X87_ADD, X87_SUB, X87_MUL, X87_DIV, X87_SQRT}) {
            if (op == X87_SQRT) a = std::fabs(a);
            for (const int width : {24, 53}) {
                for (unsigned direction = 0; direction < 4; ++direction) {
                    x87_fninit(c);
                    x87_push(c, b);
                    x87_push(c, a);
                    x87_fldcw(c, uint16_t((width == 24 ? 0x007F : 0x027F) | direction << 10));
                    instruction(c, op);
                    const double got = x87_get(c, 0), wanted = reference(op, a, b, width, direction);
                    ++nue_test::checks();
                    if (bits(got) != bits(wanted) && ++nue_test::failures() < 20) {
                        std::printf("  %s %.17g, %.17g in %d bits, direction %u: %.17g, not %.17g\n", kNames[op], a, b, width, direction, got, wanted);
                    }
                }
            }
        }
    }
}

TEST_CASE(precision) {
    Unit u;
    X86Context& c = u.ctx;
    // A value that was stored as a float is equal to itself computed again: what the Xbox's titles rely on.
    const float k = 1 / 255.0f;
    const double computed = u.two(0x007F, k, 96, [](X86Context& x) { x87_op<X87_MUL>(x, 0, 1); });
    CHECK_BITS(computed, double(x87_fst_f32(c)));
    const double wide = u.two(0x027F, k, 96, [](X86Context& x) { x87_op<X87_MUL>(x, 0, 1); });
    CHECK(bits(wide) != bits(double(float(wide))));
    // By significand, never by exponent: beyond a float's range nothing becomes infinity or 0.
    CHECK_BITS(u.two(0x007F, 1e30, 1e30, [](X86Context& x) { x87_op<X87_MUL>(x, 0, 1); }), reference(X87_MUL, 1e30, 1e30, 24, 0));
    CHECK_BITS(u.two(0x007F, 0x1.000002p-100, 0x1.000002p-100, [](X86Context& x) { x87_op<X87_MUL>(x, 0, 1); }), 0x1.000004p-200);
    CHECK_BITS(u.two(0x007F, 0x1.fffffep127, 0x1p103, [](X86Context& x) { x87_op<X87_ADD>(x, 0, 1); }), 0x1p128);
    // Precision control belongs to five operations. Loads, compares and the others ignore it.
    CHECK_BITS(u.one(0x007F, 0.1, [](X86Context& x) { x87_fchs(x); }), -0.1);
    CHECK_BITS(u.two(0x007F, 1, 0.1, x87_fscale), 0.2);
    // The rounding a host is left in by ldmxcsr does not reach the x87.
    for (const uint32_t mxcsr : {0x3F80u, 0x5F80u, 0x7F80u, 0xFF80u}) {
        u.clear();
        x87_push(c, 3);
        x87_push(c, 1);
        x86_ldmxcsr(c, mxcsr);
        x87_op<X87_DIV>(c, 0, 1);
        x87_fldcw(c, 0x007F);
        x87_fld_st(c, 1);
        x87_op_value<X87_DIVR>(c, 1);
        x86_ldmxcsr(c, 0x1F80);
        CHECK_BITS(x87_get(c, 1), 1.0 / 3);
        CHECK_BITS(x87_get(c, 0), double(1.0f / 3));
    }
}

TEST_CASE(not_numbers) {
    Unit u;
    X86Context& c = u.ctx;
    const double one = real(0x7FF8000000000001ull), two = real(0xFFF8000000000002ull), minus_one = real(0xFFF8000000000001ull);
    const auto add = [](X86Context& x) { x87_op<X87_ADD>(x, 0, 1); };
    CHECK_BITS(u.two(0x007F, one, 1, add), one);
    CHECK_EQ(c.fsw & X87_IE, 0u);
    CHECK_BITS(u.two(0x007F, one, two, add), two);                                           // the larger significand, whichever register it is in
    CHECK_BITS(u.two(0x007F, two, one, add), two);
    CHECK_BITS(u.two(0x007F, minus_one, one, add), one);                                     // the positive one of two alike
    const struct { X87Op op; double a, b, r; unsigned flags; } rows[] = {
        {X87_SUB, kInfinity, kInfinity, kDefault, X87_IE}, {X87_ADD, kInfinity, kInfinity, kInfinity, 0}, {X87_MUL, 0.0, -kInfinity, kDefault, X87_IE}, {X87_DIV, 0.0, 0.0, kDefault, X87_IE},
        {X87_DIV, kInfinity, -kInfinity, kDefault, X87_IE}, {X87_DIV, -1, 0.0, -kInfinity, X87_ZE}, {X87_DIV, 1, -0.0, -kInfinity, X87_ZE}, {X87_DIV, kInfinity, -0.0, -kInfinity, 0},
        {X87_DIV, 3, -kInfinity, -0.0, 0}, {X87_SQRT, -1, 0, kDefault, X87_IE}, {X87_SQRT, -0.0, 0, -0.0, 0}, {X87_SQRT, kInfinity, 0, kInfinity, 0}, {X87_SQRT, -kInfinity, 0, kDefault, X87_IE},
        {X87_ADD, -0.0, -0.0, -0.0, 0}, {X87_ADD, 0.0, -0.0, 0.0, 0}, {X87_MUL, -3, 0.0, -0.0, 0}, {X87_ADD, 5, 0.0, 5, 0},
    };
    for (const auto& r : rows) {
        for (const uint16_t control : {uint16_t(0x027F), uint16_t(0x007F), uint16_t(0x0C7F), uint16_t(0x0E7F)}) {
            CHECK_BITS(u.two(control, r.b, r.a, [&](X86Context& x) { instruction(x, r.op); }), r.r);
            CHECK_EQ(c.fsw & (X87_IE | X87_ZE), r.flags);
        }
    }
    CHECK_BITS(u.two(0x047F, 1.0, -1.0, add), -0.0);                                         // rounding down, a sum that cancels is -0
    CHECK_BITS(u.two(0x047F, 0.0, 0.0, add), 0.0);
}

// st0 = 7, st1 = 2, every operation both ways, and the destinations.
TEST_CASE(operands) {
    Unit u;
    X86Context& c = u.ctx;
    const auto start = [&] { u.clear(); x87_push(c, 2); x87_push(c, 7); };
    start(); x87_op<X87_SUB>(c, 0, 1); CHECK_BITS(x87_get(c, 0), 5.0); CHECK_BITS(x87_get(c, 1), 2.0);
    start(); x87_op<X87_SUBR>(c, 0, 1); CHECK_BITS(x87_get(c, 0), -5.0);
    start(); x87_op<X87_SUB>(c, 1, 0); CHECK_BITS(x87_get(c, 1), -5.0); CHECK_BITS(x87_get(c, 0), 7.0);
    start(); x87_op<X87_SUBR>(c, 1, 0); CHECK_BITS(x87_get(c, 1), 5.0);
    start(); x87_op<X87_DIV>(c, 0, 1); CHECK_BITS(x87_get(c, 0), 3.5);
    start(); x87_op<X87_DIVR>(c, 1, 0); CHECK_BITS(x87_get(c, 1), 3.5);
    start(); x87_op_value<X87_SUBR>(c, 10); CHECK_BITS(x87_get(c, 0), 3.0);
    start(); x87_op_value<X87_DIVR>(c, 14); CHECK_BITS(x87_get(c, 0), 2.0);
    start(); x87_op_value<X87_MUL>(c, 3); CHECK_BITS(x87_get(c, 0), 21.0);
}

TEST_CASE(remainders) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double a, b, r; unsigned quotient; } cut[] = {
        {7, 2, 1, 3}, {-7, 2, -1, 3}, {7, -2, 1, 3}, {5.5, 1.5, 1, 3}, {1, 2, 1, 0}, {6, 2, 0.0, 3}, {-6, 2, -0.0, 3}, {1e10, 3, 1, 3333333333ull & 7}, {0.0, 3, 0.0, 0}, {5, kInfinity, 5, 0},
        {5e-324, 5e-324, 0.0, 1}, {29, 4, 1, 7},
    };
    const auto quotient_bits = [](unsigned q) { return (q & 4 ? unsigned(X87_C0) : 0u) | (q & 2 ? unsigned(X87_C3) : 0u) | (q & 1 ? unsigned(X87_C1) : 0u); };
    for (const auto& r : cut) {
        CHECK_BITS(u.two(0x007F, r.b, r.a, x87_fprem), r.r);
        CHECK_EQ(c.fsw & X87_CC, quotient_bits(r.quotient));
        CHECK_EQ(u.depth(), 2);
    }
    const struct { double a, b, r; unsigned quotient; } nearest[] = {{7, 2, -1, 4}, {5, 2, 1, 2}, {-5, 2, -1, 2}, {3, 2, -1, 2}, {1, 2, 1, 0}, {1.5, 2, -0.5, 1}, {0.9, 2, 0.9, 0}, {6, 2, 0.0, 3}, {0.4, 1, 0.4, 0}};
    for (const auto& r : nearest) {
        CHECK_BITS(u.two(0x027F, r.b, r.a, x87_fprem1), r.r);
        CHECK_EQ(c.fsw & X87_CC, quotient_bits(r.quotient));
    }
    // The loop of every program that uses it, against the C library: the exponents are up to 2,000 apart.
    Random random{9};
    for (int n = 0; n < 2000; ++n) {
        const double a = random.real(-20, n & 1 ? 1000 : 60), b = random.real(-20, 20);
        for (const bool to_nearest : {false, true}) {
            u.clear();
            x87_push(c, b);
            x87_push(c, a);
            int turns = 0;
            do { if (to_nearest) x87_fprem1(c); else x87_fprem(c); } while ((c.fsw & X87_C2) && ++turns < 100);
            CHECK_BITS(x87_get(c, 0), to_nearest ? std::remainder(a, b) : std::fmod(a, b));
            CHECK(turns < 40);
        }
    }
    CHECK_BITS(u.two(0x027F, 0.0, 5, x87_fprem), kDefault);
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    CHECK_BITS(u.two(0x027F, 5, kInfinity, x87_fprem), kDefault);
    // 64-bit integers keep all their bits here.
    u.clear();
    x87_push(c, 10);
    x87_fild64(c, 9223372036854775807ll);
    x87_fprem(c);
    CHECK_BITS(x87_get(c, 0), 7.0);
}

TEST_CASE(scaling) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double a, by, r; } rows[] = {{1.5, 3.9, 12}, {1.5, -3.9, 0.1875}, {1.5, 0.9, 1.5}, {-3, -1074, -0x1p-1074 * 3}, {1, 70000, kInfinity}, {-1, -1e300, -0.0}, {0.0, 5, 0.0}, {3, 0.0, 3},
                                               {2, kInfinity, kInfinity}, {-2, -kInfinity, -0.0}, {kInfinity, 3, kInfinity}, {0.0, kInfinity, kDefault}, {kInfinity, -kInfinity, kDefault}, {5e-324, 1074, 1}};
    for (const auto& r : rows) CHECK_BITS(u.two(0x007F, r.by, r.a, x87_fscale), r.r);
    const struct { double v, exponent, significand; } parts[] = {{12, 3, 1.5}, {-0.1, -4, -1.6}, {5e-324, -1074, 1}, {0.0, -kInfinity, 0.0}, {-0.0, -kInfinity, -0.0}, {-kInfinity, kInfinity, -kInfinity}, {1, 0.0, 1}};
    for (const auto& r : parts) {
        CHECK_BITS(u.one(0x027F, r.v, x87_fxtract), r.significand);
        CHECK_BITS(x87_get(c, 1), r.exponent);
        CHECK_EQ(u.depth(), 2);
        CHECK_EQ(c.fsw & X87_ZE, r.v == 0 ? X87_ZE : 0u);
    }
}

TEST_MAIN_BEGIN
RUN(directions);
RUN(precision);
RUN(not_numbers);
RUN(operands);
RUN(remainders);
RUN(scaling);
TEST_MAIN_END
