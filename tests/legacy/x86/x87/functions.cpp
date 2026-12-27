// The transcendentals. The answers come from make_table.py, which knows nothing of how they are computed here: exact rows, and a digest over thousands of arguments, so
// that every host has to give the same bits. What the table cannot say (infinities, zeros, arguments out of range, the stack) follows.
#include "unit.hpp"

#include "functions_table.hpp"

using namespace x87_test;

static void run(const char* name, X86Context& c) {
    static constexpr struct { const char* name; void (*f)(X86Context&); } kFunctions[] = {{"fsin", x87_fsin}, {"fcos", x87_fcos}, {"fptan", x87_fptan}, {"f2xm1", x87_f2xm1}, {"fpatan", x87_fpatan},
                                                                                          {"fyl2x", x87_fyl2x}, {"fyl2xp1", x87_fyl2xp1}};
    for (const auto& f : kFunctions) if (!std::strcmp(f.name, name)) return f.f(c);
    std::printf("no function %s\n", name);
    std::exit(1);
}

TEST_CASE(table) {
    Unit u;
    X86Context& c = u.ctx;
    for (const Expected& e : kExpected) {
        const bool two = e.signed1 || e.low1 != e.high1, pushes = !std::strcmp(e.name, "fptan");
        const auto answer = [&](double st1, double st0) {
            x87_fninit(c);
            if (two) x87_push(c, st1);
            x87_push(c, st0);
            run(e.name, c);
            if (pushes) x87_pop(c);
            return x87_get(c, 0);
        };
        for (int n = 0; n < e.row_count; ++n) {
            const Row& r = e.rows[n];
            const uint64_t got = bits(answer(real(r.st1), real(r.st0)));
            if (got != r.result) std::printf("  %s(%.17g, %.17g): %.17g, not %.17g\n", e.name, real(r.st1), real(r.st0), real(got), real(r.result));
            CHECK_EQ(got, r.result);
            CHECK_EQ(u.depth(), 1);
        }
        Random random{e.seed};
        uint64_t digest = 0xCBF29CE484222325ull;
        for (int n = 0; n < e.count; ++n) {
            const double st1 = two ? random.real(e.low1, e.high1, e.signed1) : 0, st0 = random.real(e.low0, e.high0, e.signed0);
            digest = (digest ^ bits(answer(st1, st0))) * 0x100000001B3ull;
        }
        if (digest != e.digest) std::printf("  %s: digest %016llx, not %016llx\n", e.name, (unsigned long long)digest, (unsigned long long)e.digest);
        CHECK(digest == e.digest);
    }
}

TEST_CASE(sine_and_its_sisters) {
    Unit u;
    X86Context& c = u.ctx;
    CHECK_BITS(u.one(0x027F, 0x1.921fb54442d18p+1, x87_fsin), 1.2246063538223773e-16);       // the processor's pi has 66 bits, and shows here
    CHECK_BITS(u.one(0x027F, -0.0, x87_fsin), -0.0);
    CHECK_BITS(u.one(0x027F, 0.0, x87_fcos), 1.0);
    CHECK_BITS(u.one(0x027F, 1e-300, x87_fsin), 1e-300);
    CHECK_BITS(u.one(0x027F, 5e-324, x87_fsin), 5e-324);
    for (const double v : {0x1p63, -0x1p63, 1e300}) {                                         // out of range: C2, and nothing else changes
        for (void (*f)(X86Context&) : {x87_fsin, x87_fcos, x87_fsincos, x87_fptan}) {
            CHECK_BITS(u.one(0x027F, v, f), v);
            CHECK_EQ(c.fsw & X87_CC, X87_C2);
            CHECK_EQ(u.depth(), 1);
        }
    }
    CHECK(std::fabs(u.one(0x027F, 0x1.fffffffffffffp62, x87_fsin)) <= 1);                    // the last one in range
    CHECK_EQ(c.fsw & X87_C2, 0u);
    CHECK_BITS(u.one(0x027F, kInfinity, x87_fcos), kDefault);
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    CHECK_BITS(u.one(0x027F, real(0x7FF8000000000007ull), x87_fsin), real(0x7FF8000000000007ull));
    CHECK_EQ(c.fsw & X87_IE, 0u);
    u.one(0x027F, 0.5, x87_fsincos);                                                          // the cosine on top of the sine
    CHECK_EQ(u.depth(), 2);
    CHECK_BITS(x87_get(c, 0), 0.8775825618903728);
    CHECK_BITS(x87_get(c, 1), 0.479425538604203);
    u.one(0x027F, 0.5, x87_fptan);                                                            // and a one on top of the tangent
    CHECK_EQ(u.depth(), 2);
    CHECK_BITS(x87_get(c, 0), 1.0);
    CHECK_BITS(x87_get(c, 1), 0.5463024898437905);
    x87_fninit(c);
    for (int n = 0; n < 8; ++n) x87_push(c, 0.5);
    x87_fsincos(c);                                                                           // no room
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_BITS(x87_get(c, 1), kDefault);
    CHECK_EQ(c.fsw & (X87_IE | X87_SF | X87_C1), X87_IE | X87_SF | X87_C1);
    x87_fninit(c);
    x87_fsin(c);
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_EQ(c.fsw & (X87_IE | X87_SF | X87_C1), X87_IE | X87_SF);
    // The rounding field: the sine of 1 lies between two doubles.
    const double nearest = u.one(0x027F, 1, x87_fsin), down = u.one(0x067F, 1, x87_fsin), up = u.one(0x0A7F, 1, x87_fsin), zero = u.one(0x0E7F, 1, x87_fsin);
    CHECK_EQ(bits(up) - bits(down), 1u);
    CHECK(nearest == up || nearest == down);
    CHECK_BITS(zero, down);
    CHECK_BITS(u.one(0x067F, -1, x87_fsin), -up);
}

TEST_CASE(arc_tangent) {
    Unit u;
    constexpr double kPi = 0x1.921fb54442d18p+1, kHalf = 0x1.921fb54442d18p+0, kQuarter = 0x1.921fb54442d18p-1, kThree = 0x1.2d97c7f3321d2p+1;
    const struct { double y, x, r; } rows[] = {
        {0.0, 1, 0.0}, {-0.0, 1, -0.0}, {0.0, 0.0, 0.0}, {-0.0, 0.0, -0.0}, {0.0, -1, kPi}, {-0.0, -1, -kPi}, {0.0, -0.0, kPi}, {-0.0, -0.0, -kPi}, {1, 0.0, kHalf}, {-1, 0.0, -kHalf}, {1, -0.0, kHalf},
        {kInfinity, 5, kHalf}, {-kInfinity, -5, -kHalf}, {kInfinity, kInfinity, kQuarter}, {-kInfinity, kInfinity, -kQuarter}, {kInfinity, -kInfinity, kThree}, {-kInfinity, -kInfinity, -kThree},
        {5, kInfinity, 0.0}, {-5, kInfinity, -0.0}, {5, -kInfinity, kPi}, {-5, -kInfinity, -kPi}, {1e-300, 1, 1e-300}, {1, 1e300, 1e-300}, {1e-200, 1e200, 0.0}, {5e-324, 1, 5e-324},
        {5e-324, -1, kPi}, {1e308, 1e-308, kHalf}, {5e-324, 5e-324, kQuarter},
    };
    for (const auto& r : rows) {
        CHECK_BITS(u.two(0x027F, r.y, r.x, x87_fpatan), r.r);
        CHECK_EQ(u.depth(), 1);
        CHECK_EQ(u.ctx.fsw & X87_IE, 0u);
    }
}

TEST_CASE(logarithms) {
    Unit u;
    X86Context& c = u.ctx;
    enum { None = 0, Invalid = X87_IE, Division = X87_ZE };
    const struct { double y, x, r; unsigned flags; } rows[] = {
        {1, 8, 3, None}, {1, 0.125, -3, None}, {-2, 0x1p1000, -2000, None}, {5, 1, 0.0, None}, {-5, 1, -0.0, None}, {0.0, 8, 0.0, None}, {0.0, 0.5, -0.0, None}, {1, 0x1p-1074, -1074, None},
        {1, 0.0, -kInfinity, Division}, {-1, -0.0, kInfinity, Division}, {0.0, 0.0, kDefault, Invalid}, {1, -1, kDefault, Invalid}, {1, -kInfinity, kDefault, Invalid},
        {1, kInfinity, kInfinity, None}, {-1, kInfinity, -kInfinity, None}, {0.0, kInfinity, kDefault, Invalid}, {kInfinity, 1, kDefault, Invalid}, {kInfinity, 2, kInfinity, None},
        {kInfinity, 0.5, -kInfinity, None}, {kInfinity, 0.0, -kInfinity, None}, {-kInfinity, -2, kDefault, Invalid}, {1e308, 1e10, kInfinity, None},
    };
    for (const auto& r : rows) {
        CHECK_BITS(u.two(0x027F, r.y, r.x, x87_fyl2x), r.r);
        CHECK_EQ(c.fsw & 0x7Fu, r.flags);
        CHECK_EQ(u.depth(), 1);
    }
    const struct { double y, x, r; unsigned flags; } plus[] = {
        {1, 0.0, 0.0, None}, {1, -0.0, -0.0, None}, {-1, 0.0, -0.0, None}, {0.0, -0.1, -0.0, None}, {1, 1, 1, None}, {2, 3, 4, None}, {1, 1e-300, 1.4426950408889634e-300, None}, {1, kInfinity, kInfinity, None},
        {0.0, kInfinity, kDefault, Invalid}, {1, -kInfinity, kDefault, Invalid}, {kInfinity, 0.0, kDefault, Invalid}, {kInfinity, -0.1, -kInfinity, None}, {1, -0.5, -1, None},
    };
    for (const auto& r : plus) {
        CHECK_BITS(u.two(0x027F, r.y, r.x, x87_fyl2xp1), r.r);
        CHECK_EQ(c.fsw & 0x7Fu, r.flags);
        CHECK_EQ(u.depth(), 1);
    }
    const struct { double x, r; } powers[] = {{0.0, 0.0}, {-0.0, -0.0}, {1, 1}, {-1, -0.5}, {-kInfinity, -1}, {kInfinity, kInfinity}, {0.5, 0.41421356237309503}, {-0.5, -0.2928932188134525}, {1e-300, 6.931471805599453e-301},
                                              {0x1.fffffffffffffp-1, 0x1.fffffffffffffp-1}};
    for (const auto& r : powers) CHECK_BITS(u.one(0x027F, r.x, x87_f2xm1), r.r);
    u.two(0x027F, kDefault, 2, x87_fyl2x);
    CHECK_BITS(x87_get(c, 0), kDefault);
}

// What a C library makes of them: x to the power of y as 2^(y log2 x), with the integer part taken out by frndint and put back by fscale.
TEST_CASE(power) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double x, y, r; } rows[] = {{2, 10, 1024}, {10, 3, 1000}, {2, 0.5, 1.4142135623730951}, {0.5, 3, 0.125}, {9, 0.5, 3}};
    for (const auto& r : rows) {
        u.clear();
        x87_push(c, r.y);
        x87_push(c, r.x);
        x87_fyl2x(c);
        x87_fld_st(c, 0);
        x87_frndint(c);
        x87_op<X87_SUB>(c, 1, 0);
        x87_fxch(c, 1);
        x87_f2xm1(c);
        x87_op_value<X87_ADD>(c, 1);
        x87_fscale(c);
        x87_fst_st(c, 1);
        x87_pop(c);
        CHECK_NEAR(x87_get(c, 0), r.r, r.r * 4e-15);                                          // 53 bits for the logarithm of the console's 64
        CHECK_EQ(u.depth(), 1);
        CHECK_EQ(c.fsw & 0x7Fu, 0u);
    }
}

TEST_MAIN_BEGIN
RUN(table);
RUN(sine_and_its_sisters);
RUN(arc_tangent);
RUN(logarithms);
RUN(power);
TEST_MAIN_END
