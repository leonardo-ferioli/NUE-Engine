// The stack, loads and stores, integers, decimals, ten-byte values, exchanges, compares, the control and status words.
#include "unit.hpp"

using namespace x87_test;

TEST_CASE(stack) {
    Unit u;
    X86Context& c = u.ctx;
    for (int n = 0; n < 8; ++n) x87_push(c, n);
    CHECK_EQ(u.depth(), 8);
    CHECK_EQ(c.ftop, 0);
    CHECK_EQ(x87_fnstsw(c), 0);
    for (unsigned i = 0; i < 8; ++i) CHECK_BITS(x87_get(c, i), 7.0 - i);
    x87_push(c, 1);                                                                          // the ninth
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_EQ(x87_fnstsw(c), 7 << 11 | X87_IE | X87_SF | X87_C1);
    x87_fnclex(c);
    CHECK_EQ(x87_fnstsw(c), 7 << 11 | X87_C1);
    x87_fninit(c);
    CHECK_EQ(c.fcw, 0x037F);
    CHECK_EQ(u.depth(), 0);
    CHECK_BITS(x87_fst_f64(c), kDefault);                                                    // an empty register is read
    CHECK_EQ(x87_fnstsw(c), X87_IE | X87_SF);
    CHECK_EQ(x87_fist<int32_t>(c), INT32_MIN);
    CHECK_EQ(std::bit_cast<uint32_t>(x87_fst_f32(c)), 0xFFC00000u);
    CHECK_EQ(x87_fst_f80(c).hi, 0xFFFF);
    x87_fninit(c);
    x87_push(c, 3);
    x87_op<X87_ADD>(c, 0, 1);                                                                // with an empty st1
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_EQ(u.depth(), 1);
    CHECK_EQ(x87_fnstsw(c), 7 << 11 | X87_IE | X87_SF);
    x87_fninit(c);
    x87_push(c, 3);
    x87_fxch(c, 1);                                                                          // the empty one arrives as a NaN, and both are full
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_BITS(x87_get(c, 1), 3.0);
    CHECK_EQ(u.depth(), 2);
    x87_fninit(c);
    x87_push(c, 1); x87_push(c, 2); x87_push(c, 3);
    x87_fincstp(c);                                                                          // top only
    CHECK_BITS(x87_get(c, 0), 2.0);
    CHECK_EQ(u.depth(), 3);
    x87_fdecstp(c);
    x87_ffree(c, 1);
    CHECK_EQ(u.depth(), 2);
    x87_fxam(c);
    CHECK_EQ(c.fsw & X87_CC, X87_C2);
    x87_pop(c);
    x87_fxam(c);
    CHECK_EQ(c.fsw & X87_CC, X87_C3 | X87_C0);
    x87_emms(c);
    CHECK_EQ(u.depth(), 0);
}

TEST_CASE(registers) {
    Unit u;
    X86Context& c = u.ctx;
    x87_push(c, 1); x87_push(c, 2); x87_push(c, 3);                                          // 3 2 1
    x87_fxch(c, 2);
    CHECK(x87_get(c, 0) == 1 && x87_get(c, 1) == 2 && x87_get(c, 2) == 3);
    x87_fld_st(c, 1);                                                                        // 2 1 2 3
    CHECK(x87_get(c, 0) == 2 && u.depth() == 4);
    x87_fst_st(c, 3);
    CHECK(x87_get(c, 3) == 2);
    x87_fst_st(c, 5);                                                                        // into an empty one, which is full then
    CHECK(x87_get(c, 5) == 2 && u.depth() == 5);
    x87_fcmov(c, 1, false);
    CHECK(x87_get(c, 0) == 2);
    x87_fcmov(c, 1, true);
    CHECK(x87_get(c, 0) == 1);
    x87_fninit(c);
    x87_push(c, kX87Pi);
    x87_fchs(c);
    CHECK_BITS(x87_get(c, 0), -3.141592653589793);
    x87_fabs(c);
    CHECK_BITS(x87_get(c, 0), 3.141592653589793);
    CHECK_BITS(kX87L2T, 3.321928094887362);
    CHECK_BITS(kX87L2E, 1.4426950408889634);
    CHECK_BITS(kX87Lg2, 0.3010299956639812);
    CHECK_BITS(kX87Ln2, 0.6931471805599453);
}

TEST_CASE(floats) {
    Unit u;
    X86Context& c = u.ctx;
    // Every direction, against the neighbours of 1/3, of a number too large and of one that needs a denormal.
    const struct { double v; uint32_t to[4]; } rows[] = {
        {1.0 / 3, {0x3EAAAAABu, 0x3EAAAAAAu, 0x3EAAAAABu, 0x3EAAAAAAu}},
        {-1.0 / 3, {0xBEAAAAABu, 0xBEAAAAABu, 0xBEAAAAAAu, 0xBEAAAAAAu}},
        {1e300, {0x7F800000u, 0x7F7FFFFFu, 0x7F800000u, 0x7F7FFFFFu}},
        {-1e300, {0xFF800000u, 0xFF800000u, 0xFF7FFFFFu, 0xFF7FFFFFu}},
        {1e-40, {0x000116C2u, 0x000116C2u, 0x000116C3u, 0x000116C2u}},
        {1e-300, {0x00000000u, 0x00000000u, 0x00000001u, 0x00000000u}},
        {-1e-300, {0x80000000u, 0x80000001u, 0x80000000u, 0x80000000u}},
        {0x1.000001p0, {0x3F800000u, 0x3F800000u, 0x3F800001u, 0x3F800000u}},             // half way: to the even one
        {0x1.000003p0, {0x3F800002u, 0x3F800001u, 0x3F800002u, 0x3F800001u}},
        {0x1.ffffffp127, {0x7F800000u, 0x7F7FFFFFu, 0x7F800000u, 0x7F7FFFFFu}},
        {-0.0, {0x80000000u, 0x80000000u, 0x80000000u, 0x80000000u}},
        {kInfinity, {0x7F800000u, 0x7F800000u, 0x7F800000u, 0x7F800000u}},
        {1.5, {0x3FC00000u, 0x3FC00000u, 0x3FC00000u, 0x3FC00000u}},
        {-std::numeric_limits<double>::quiet_NaN(), {0xFFC00000u, 0xFFC00000u, 0xFFC00000u, 0xFFC00000u}},
    };
    for (const auto& r : rows) {
        for (unsigned direction = 0; direction < 4; ++direction) {
            x87_fninit(c);
            x87_push(c, r.v);
            x87_fldcw(c, uint16_t(0x027F | direction << 10));
            const uint32_t stored = std::bit_cast<uint32_t>(x87_fst_f32(c));
            if (stored != r.to[direction]) std::printf("  %g, direction %u: %08x\n", r.v, direction, stored);
            CHECK_EQ(stored, r.to[direction]);
        }
    }
    // With flush-to-zero in MXCSR the x87 still stores denormals, and the same with SSE rounding upwards.
    for (const uint32_t mxcsr : {0x9F80u, 0x5F80u}) {
        x87_fninit(c);
        x86_ldmxcsr(c, mxcsr);
        CHECK_EQ(c.mxcsr, mxcsr);
        x87_push(c, 1e-40);
        const uint32_t small_one = std::bit_cast<uint32_t>(x87_fst_f32(c));
        x87_fld(c, x87_f32(std::bit_cast<float>(0x80000001u)));
        const double loaded = x87_get(c, 0);
        x87_push(c, 0.1);
        x87_op_value<X87_ADD>(c, 0.2);
        const double sum = x87_get(c, 0);
        x87_push(c, 2.5);
        const int32_t integer = x87_fist<int32_t>(c);
        x86_ldmxcsr(c, 0x1F80);
        CHECK_EQ(small_one, 0x000116C2u);
        CHECK_BITS(loaded, -0x1p-149);
        CHECK_BITS(sum, 0.30000000000000004);
        CHECK_EQ(integer, 2);
    }
    x87_fninit(c);
    x87_fld(c, real(0x7FF0000000000001ull));                                                 // a signalling NaN is quiet when it arrives
    CHECK_BITS(x87_get(c, 0), real(0x7FF8000000000001ull));
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    x87_fnclex(c);
    x87_fld(c, x87_f32(std::bit_cast<float>(0xFF800003u)));
    CHECK_BITS(x87_get(c, 0), real(0xFFF8000060000000ull));
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    x87_fnclex(c);
    x87_op_value<X87_ADD>(c, x87_f32(std::bit_cast<float>(0x7FC00001u)));                    // a quiet one passes
    CHECK_EQ(c.fsw & X87_IE, 0u);
}

TEST_CASE(integers) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double v; int32_t to[4]; } rows[] = {
        {2.5, {2, 2, 3, 2}}, {3.5, {4, 3, 4, 3}}, {-2.5, {-2, -3, -2, -2}}, {-0.75, {-1, -1, 0, 0}}, {0.5, {0, 0, 1, 0}},
        {2147483647.5, {INT32_MIN, 2147483647, INT32_MIN, 2147483647}}, {-2147483648.5, {INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN}}, {1e10, {INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN}},
        {kDefault, {INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN}}, {-kInfinity, {INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN}}, {123456.0, {123456, 123456, 123456, 123456}},
    };
    for (const auto& r : rows) {
        for (unsigned direction = 0; direction < 4; ++direction) {
            x87_fninit(c);
            x87_push(c, r.v);
            x87_fldcw(c, uint16_t(0x007F | direction << 10));
            CHECK_EQ(x87_fist<int32_t>(c), r.to[direction]);
        }
    }
    const auto as16 = [&](double v) { x87_fninit(c); x87_push(c, v); return x87_fist<int16_t>(c); };
    CHECK_EQ(as16(32767), 32767);
    CHECK_EQ(c.fsw & X87_IE, 0u);
    CHECK_EQ(as16(32767.5), INT16_MIN);
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    CHECK_EQ(as16(-32768), INT16_MIN);
    CHECK_EQ(as16(70000), INT16_MIN);
    const auto as64 = [&](double v) { x87_fninit(c); x87_push(c, v); return x87_fist<int64_t>(c); };
    CHECK_EQ(as64(-1e18), -1000000000000000000ll);
    CHECK_EQ(as64(0x1p63), INT64_MIN);
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    CHECK_EQ(as64(-0x1p63), INT64_MIN);
    CHECK_EQ(c.fsw & X87_IE, 0u);

    // What a title copies with fild and fistp arrives, by whatever way it goes.
    for (const int64_t v : {INT64_MAX, INT64_MIN, int64_t(0x7FF0000000000001ll), int64_t(-0x0123456789ABCDEFll), int64_t(0), int64_t(-1), int64_t(1) << 53 | 1}) {
        x87_fninit(c);
        x87_fild64(c, v);
        CHECK_EQ(x87_fist<int64_t>(c), v);
        x87_push(c, 1);
        x87_fxch(c, 1);
        CHECK_EQ(x87_fist<int64_t>(c), v);
        x87_fld_st(c, 0);
        x87_fst_st(c, 2);
        x87_pop(c); x87_pop(c);
        CHECK_EQ(x87_fist<int64_t>(c), v);
        x87_frndint(c);
        const X87Tbyte t = x87_fst_f80(c);
        x87_fld_f80(c, t.lo, t.hi);
        CHECK_EQ(x87_fist<int64_t>(c), v);
        if (v != INT64_MIN) {
            x87_fchs(c);
            CHECK_EQ(x87_fist<int64_t>(c), -v);
            x87_fabs(c);
            CHECK_EQ(x87_fist<int64_t>(c), v < 0 ? -v : v);
        }
        x87_push(c, 2);                                                                      // a register that held an integer holds a double afterwards
        x87_fst_st(c, 1);
        CHECK_EQ(c.fint >> x87_index(c, 1) & 1, 0);
        CHECK_BITS(x87_get(c, 1), 2.0);
    }
    x87_fninit(c);
    x87_fild64(c, INT64_MAX);
    CHECK_EQ(x87_fist<int32_t>(c), INT32_MIN);
    CHECK_EQ(c.fsw & X87_IE, X87_IE);
    x87_op_value<X87_SUB>(c, 1);                                                             // arithmetic sees the nearest double
    CHECK_BITS(x87_get(c, 0), 0x1p63);
    for (int n = 0; n < 7; ++n) x87_fild64(c, n);
    x87_fild64(c, INT64_MAX);                                                                // and an overflow leaves no integer behind
    CHECK_BITS(x87_get(c, 0), kDefault);
    CHECK_EQ(x87_fist<int64_t>(c), INT64_MIN);

    const struct { double v; double to[4]; } whole[] = {{-2.5, {-2, -3, -2, -2}}, {0.3, {0, 0, 1, 0}}, {-0.3, {-0.0, -1, -0.0, -0.0}}, {1.5, {2, 1, 2, 1}}, {1e300, {1e300, 1e300, 1e300, 1e300}},
                                                       {4503599627370495.5, {4503599627370496.0, 4503599627370495.0, 4503599627370496.0, 4503599627370495.0}}};
    for (const auto& r : whole) {
        for (unsigned direction = 0; direction < 4; ++direction) {
            CHECK_BITS(u.one(uint16_t(0x027F | direction << 10), r.v, [](X86Context& x) { x87_frndint(x); }), r.to[direction]);
            CHECK_BITS(x87_round_integer(r.v, direction), r.to[direction]);
        }
    }
}

TEST_CASE(ten_bytes) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double v; uint64_t lo; uint16_t hi; } rows[] = {
        {1, 0x8000000000000000ull, 0x3FFF}, {-2.5, 0xA000000000000000ull, 0xC000}, {0, 0, 0}, {-0.0, 0, 0x8000}, {kInfinity, 0x8000000000000000ull, 0x7FFF},
        {-kInfinity, 0x8000000000000000ull, 0xFFFF}, {kDefault, 0xC000000000000000ull, 0xFFFF}, {5e-324, 0x8000000000000000ull, 0x3BCD}, {0.1, 0xCCCCCCCCCCCCD000ull, 0x3FFB},
        {real(0x7FF8000000000005ull), 0xC000000000002800ull, 0x7FFF}, {1.7976931348623157e308, 0xFFFFFFFFFFFFF800ull, 0x43FE},
    };
    for (const auto& r : rows) {
        x87_fninit(c);
        x87_push(c, r.v);
        const X87Tbyte t = x87_fst_f80(c);
        CHECK(t.lo == r.lo && t.hi == r.hi);
        x87_fld_f80(c, r.lo, r.hi);
        CHECK_BITS(x87_get(c, 0), r.v);
    }
    const auto load = [&](uint64_t lo, uint16_t hi) { x87_fninit(c); x87_fld_f80(c, lo, hi); return x87_get(c, 0); };
    CHECK_BITS(load(0xC90FDAA22168C235ull, 0x4000), 3.141592653589793);                    // pi with 64 bits
    CHECK_BITS(load(0x8000000000000400ull, 0x3FFF), 1.0);                                   // half way: to the even one
    CHECK_BITS(load(0x8000000000000C00ull, 0x3FFF), 0x1.0000000000002p0);
    CHECK_BITS(load(0xFFFFFFFFFFFFFC00ull, 0x3FFF), 2.0);
    CHECK_BITS(load(0x8000000000000000ull, 0x7000), kInfinity);                             // beyond a double
    CHECK_BITS(load(0x8000000000000000ull, 0x8001), -0.0);
    CHECK_BITS(load(0x8000000000000000ull, 0x3BCC), 0.0);                                   // half of the smallest
    CHECK_BITS(load(0x8000000000000001ull, 0x3BCC), 5e-324);
    CHECK_BITS(load(0x4000000000000000ull, 0x3FFF), kDefault);                              // without its integer bit

    // Eighteen digits and a sign.
    const struct { int64_t v; uint64_t lo; uint16_t hi; } decimals[] = {{0, 0, 0}, {1234567890123456789ll % 1000000000000000000ll, 0x4567890123456789ull, 0x0023}, {-42, 0x42, 0x8000},
                                                                       {999999999999999999ll, 0x9999999999999999ull, 0x0099}, {-100000000000000001ll, 0x0000000000000001ull, 0x8010}};
    for (const auto& r : decimals) {
        x87_fninit(c);
        x87_fild64(c, r.v);
        const X87Tbyte t = x87_fbst(c);
        CHECK(t.lo == r.lo && t.hi == r.hi);
        x87_fbld(c, r.lo, r.hi);
        CHECK_EQ(x87_fist<int64_t>(c), r.v);
    }
    const auto decimal = [&](uint16_t control, double v) { x87_fninit(c); x87_fldcw(c, control); x87_push(c, v); return x87_fbst(c); };
    X87Tbyte t = decimal(0x027F, 1e18);
    CHECK(t.lo == 0xC000000000000000ull && t.hi == 0xFFFF && (c.fsw & X87_IE));
    t = decimal(0x027F, kDefault);
    CHECK(t.lo == 0xC000000000000000ull && t.hi == 0xFFFF);
    t = decimal(0x027F, -1234.5);
    CHECK(t.lo == 0x1234 && t.hi == 0x8000 && !(c.fsw & X87_IE));
    t = decimal(0x0A7F, 1234.25);
    CHECK(t.lo == 0x1235 && t.hi == 0);
    t = decimal(0x027F, -0.25);
    CHECK(t.lo == 0 && t.hi == 0x8000);
    x87_fbld(c, 0, 0x8000);
    CHECK_BITS(x87_get(c, 0), -0.0);
}

TEST_CASE(compares) {
    Unit u;
    X86Context& c = u.ctx;
    const struct { double a, b; unsigned cc; } rows[] = {{2, 1, 0}, {1, 2, X87_C0}, {3, 3, X87_C3}, {0.0, -0.0, X87_C3}, {-kInfinity, 1, X87_C0}, {kInfinity, kInfinity, X87_C3},
                                                        {kDefault, 1, X87_C0 | X87_C2 | X87_C3}, {1, kDefault, X87_C0 | X87_C2 | X87_C3}, {kDefault, kDefault, X87_C0 | X87_C2 | X87_C3}};
    for (const auto& r : rows) {
        const bool unordered = (r.cc & X87_C2) != 0;
        u.clear();
        x87_push(c, r.b);
        x87_push(c, r.a);
        c.fsw |= X87_C1;
        x87_fucom_st(c, 1);
        CHECK_EQ(c.fsw & X87_CC, r.cc);
        CHECK_EQ(c.fsw & X87_IE, 0u);
        x87_fcom_st(c, 1);
        CHECK_EQ(c.fsw & X87_CC, r.cc);
        CHECK_EQ(c.fsw & X87_IE, unordered ? X87_IE : 0u);
        x87_fnclex(c);
        x87_fcom(c, r.b);
        CHECK_EQ(c.fsw & (X87_CC | X87_IE), r.cc | (unordered ? X87_IE : 0u));
        X86Flags f{1, 1, 1, 1, 1, 1};
        x87_fcomi<X86_ARITHMETIC, true>(c, f, 1);
        CHECK_EQ(f.cf, (r.cc & X87_C0) ? 1u : 0u);
        CHECK_EQ(f.pf, (r.cc & X87_C2) ? 1u : 0u);
        CHECK_EQ(f.zf, (r.cc & X87_C3) ? 1u : 0u);
        CHECK(f.af == 0 && f.sf == 0 && f.of == 0);
        X86Flags g{7, 7, 7, 7, 7, 7};
        x87_fcomi<X86_ZF, false>(c, g, 1);                                                  // only what somebody reads
        CHECK(g.cf == 7 && g.zf == f.zf);
        CHECK_EQ(u.depth(), 2);
    }
    const struct { double v; unsigned cc; } classes[] = {{1, X87_C2}, {-1, X87_C2 | X87_C1}, {0, X87_C3}, {-0.0, X87_C3 | X87_C1}, {kInfinity, X87_C2 | X87_C0}, {-kInfinity, X87_C2 | X87_C0 | X87_C1},
                                                         {kDefault, X87_C0 | X87_C1}, {5e-324, X87_C2}};
    for (const auto& r : classes) {
        u.one(0x027F, r.v, [](X86Context& x) { x87_fxam(x); });
        CHECK_EQ(c.fsw & X87_CC, r.cc);
    }
}

struct Raised { uint32_t address = 0, status = 0; };
class Watcher : public Machine {
public:
    Raised raised;
    void raise(X86Context&, uint32_t address, uint32_t status) override { raised = {address, status}; }
};

TEST_CASE(control) {
    Unit u;
    X86Context& c = u.ctx;
    x87_fldcw(c, 0);                                                                         // bit 6 reads as one, 13 to 15 as zero
    CHECK_EQ(c.fcw, 0x0040);
    x87_fldcw(c, 0xFFFF);
    CHECK_EQ(c.fcw, 0x1F7F);
    Watcher w;
    c.machine = &w;
    x87_fldcw(c, 0x027F);
    x87_push(c, 1);
    x87_op_value<X87_DIV>(c, 0);
    CHECK_BITS(x87_get(c, 0), kInfinity);
    CHECK_EQ(c.fsw & 0xFFu, X87_ZE);
    x87_fwait(c, 0x1000);                                                                    // masked: nothing
    CHECK_EQ(w.raised.status, 0u);
    x87_fldcw(c, 0x027B);
    CHECK_EQ(c.fsw & (X87_ES | X87_BUSY), X87_ES | X87_BUSY);
    x87_fwait(c, 0x1234);
    CHECK(w.raised.address == 0x1234 && w.raised.status == 0xC000008Eu);
    x87_fnclex(c);
    CHECK_EQ(c.fsw & 0x80FFu, 0u);
    x87_fldcw(c, 0x027E);
    x87_fchs(c);
    x87_op_value<X87_ADD>(c, kInfinity);                                                     // infinity minus infinity
    CHECK_BITS(x87_get(c, 0), kDefault);
    x87_fwait(c, 0x1235);
    CHECK(w.raised.address == 0x1235 && w.raised.status == 0xC0000090u);
    x87_fninit(c);
    x87_fldcw(c, 0x027E);
    x87_fst_f64(c);
    x87_fwait(c, 0x1236);
    CHECK_EQ(w.raised.status, 0xC0000092u);
}

TEST_MAIN_BEGIN
RUN(stack);
RUN(registers);
RUN(floats);
RUN(integers);
RUN(ten_bytes);
RUN(compares);
RUN(control);
TEST_MAIN_END
