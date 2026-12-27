// The arithmetic of vfp.h against the exact model (a32/vfp/model.hpp), bit for bit, in every rounding mode, with and without flush to zero and default NaN: results and the three
// cumulative flags that are kept. Then cases worked out by hand from the manual of the console's processor, so that model and header do not agree on something wrong.
#include "a32/vfp/inputs.hpp"
#include "nue_legacy/arm/a32/vfp.h"
#include "nue_test.h"

#include <initializer_list>

using namespace nue::legacy::arm;
using namespace vfp_test;

namespace {

A32Core g_core;

template <class F> using Two = F (*)(F, F, uint32_t&);
template <class F> using Three = F (*)(F, F, F, uint32_t&);
using ModelTwo = uint64_t (Vfp::*)(Format, uint64_t, uint64_t);
using ModelThree = uint64_t (Vfp::*)(Format, uint64_t, uint64_t, uint64_t);

// One case: asked in the guest's mode, compared with the model.
template <class F, class Call, class Model> void ask(Complaints& bad, uint32_t mode, uint64_t d, uint64_t n, uint64_t m, Call&& call, Model&& model) {
    uint32_t fpscr = mode;
    const uint64_t got = word<F>(call(fpscr));
    Vfp console(mode);
    const uint64_t wanted = model(console);
    if (got != wanted || fpscr != (mode | (console.fpscr & kKept))) bad(mode, d, n, m, got, fpscr & 0xFF, wanted, console.fpscr & kKept);
}

template <class F> void two(const char* what, Two<F> call, ModelTwo model) {
    constexpr Format f = Kind<F>::format;
    const std::vector<uint64_t> all = edges(f);
    Complaints bad{what};
    Random random(0x9E3779B97F4A7C15ull);
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        const auto one = [&](uint64_t n, uint64_t m) {
            ask<F>(bad, mode, 0, n, m, [&](uint32_t& fpscr) { return call(number<F>(n), number<F>(m), fpscr); }, [&](Vfp& v) { return (v.*model)(f, n, m); });
        };
        for (const uint64_t n : all) for (const uint64_t m : all) one(n, m);
        for (int k = 0; k < 8000; ++k) {
            const uint64_t n = random_near(f, all[random.below(uint32_t(all.size()))], random), m = random_near(f, random.below(2) ? n : all[random.below(uint32_t(all.size()))], random);
            one(n, m);
        }
    }
    if (bad.count) std::printf("  %s.%s: %d cases differ\n", what, Kind<F>::name, bad.count);
    CHECK_EQ(bad.count, 0);
}
template <class F> void three(const char* what, Three<F> call, ModelThree model) {
    constexpr Format f = Kind<F>::format;
    const std::vector<uint64_t> few = edges(f, true), all = edges(f);
    Complaints bad{what};
    Random random(0xD1B54A32D192ED03ull);
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        const auto one = [&](uint64_t d, uint64_t n, uint64_t m) {
            ask<F>(bad, mode, d, n, m, [&](uint32_t& fpscr) { return call(number<F>(d), number<F>(n), number<F>(m), fpscr); }, [&](Vfp& v) { return (v.*model)(f, d, n, m); });
        };
        for (const uint64_t d : few) for (const uint64_t n : few) for (const uint64_t m : few) one(d, n, m);
        for (int k = 0; k < 8000; ++k) {
            const uint64_t n = random_near(f, all[random.below(uint32_t(all.size()))], random), m = random_near(f, uint64_t(f.bias) << f.fraction, random);
            Vfp product(0);
            one(random_near(f, product.mul(f, n, m), random), n, m);        // a sum in which both halves count
        }
    }
    if (bad.count) std::printf("  %s.%s: %d cases differ\n", what, Kind<F>::name, bad.count);
    CHECK_EQ(bad.count, 0);
}
template <class F> void every_operation() {
    two<F>("vadd", &a32_vadd<F>, &Vfp::add);
    two<F>("vsub", &a32_vsub<F>, &Vfp::sub);
    two<F>("vmul", &a32_vmul<F>, &Vfp::mul);
    two<F>("vnmul", &a32_vnmul<F>, &Vfp::nmul);
    two<F>("vdiv", &a32_vdiv<F>, &Vfp::div);
    three<F>("vmla", &a32_vmla<F>, &Vfp::mla);
    three<F>("vmls", &a32_vmls<F>, &Vfp::mls);
    three<F>("vnmla", &a32_vnmla<F>, &Vfp::nmla);
    three<F>("vnmls", &a32_vnmls<F>, &Vfp::nmls);
}
template <class F> void roots() {
    constexpr Format f = Kind<F>::format;
    const std::vector<uint64_t> all = edges(f);
    Complaints bad{"vsqrt"};
    Random random(77);
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        const auto one = [&](uint64_t m) { ask<F>(bad, mode, 0, 0, m, [&](uint32_t& fpscr) { return a32_vsqrt(number<F>(m), fpscr); }, [&](Vfp& v) { return v.sqrt(f, m); }); };
        for (const uint64_t m : all) one(m);
        for (int k = 0; k < 8000; ++k) one(random_near(f, all[random.below(uint32_t(all.size()))], random));
    }
    CHECK_EQ(bad.count, 0);
}

}  // namespace

TEST_CASE(single) { every_operation<float>(); }
TEST_CASE(double_) { every_operation<double>(); }
TEST_CASE(square_roots) {
    roots<float>();
    roots<double>();
}
TEST_CASE(sign_bits) {                                                      // vabs and vneg touch one bit, of a NaN that signals and of a number that would be flushed as well
    const Mode host(g_core.c, kFlush | kDefaultNan);
    for (const uint64_t w : edges(kSingle)) {
        CHECK_EQ(word<float>(a32_vabs(number<float>(w))), w & 0x7FFFFFFF);
        CHECK_EQ(word<float>(a32_vneg(number<float>(w))), w ^ 0x80000000);
    }
    for (const uint64_t w : edges(kDouble)) {
        CHECK_EQ(word<double>(a32_vabs(number<double>(w))), w & 0x7FFFFFFFFFFFFFFF);
        CHECK_EQ(word<double>(a32_vneg(number<double>(w))), w ^ 0x8000000000000000);
    }
}

// From the manual's words and Table 20-6, without the model.
TEST_CASE(by_hand) {
    const auto check = [](int line, uint32_t mode, Two<float> call, uint32_t n, uint32_t m, uint32_t wanted, uint32_t flags) {
        uint32_t fpscr = mode;
        uint32_t got;
        { const Mode host(g_core.c, mode); got = uint32_t(word<float>(call(number<float>(n), number<float>(m), fpscr))); }
        if (got != wanted || fpscr != (mode | flags)) std::printf("  line %d: %08x with %x, and not %08x with %x\n", line, got, fpscr & 0xFF, wanted, flags);
        CHECK(got == wanted && fpscr == (mode | flags));
    };
    const Two<float> add = &a32_vadd<float>, sub = &a32_vsub<float>, mul = &a32_vmul<float>, nmul = &a32_vnmul<float>, div = &a32_vdiv<float>;
    constexpr uint32_t fast = kFlush | kDefaultNan, one = 0x3F800000, third = 0x40400000, infinite = 0x7F800000, largest = 0x7F7FFFFF, smallest = 0x00800000, nan = 0x7FC00000, minus = 0x80000000;
    // 1 / 3 in each mode
    check(__LINE__, fast | kNearest, div, one, third, 0x3EAAAAAB, 0);
    check(__LINE__, fast | kUp, div, one, third, 0x3EAAAAAB, 0);
    check(__LINE__, fast | kDown, div, one, third, 0x3EAAAAAA, 0);
    check(__LINE__, fast | kToZero, div, one, third, 0x3EAAAAAA, 0);
    check(__LINE__, fast | kUp, div, one | minus, third, 0xBEAAAAAA, 0);
    check(__LINE__, fast | kUp, nmul, 0x3EAAAAAB, third, 0xBF800001, 0);    // 1.0000000298 up and then turned round; a host that turns an operand round has -1 here
    // a small operand is positive zero, and so is a small result
    check(__LINE__, fast, mul, minus | 1, one, 0, 0);
    check(__LINE__, fast, mul, 1, minus | one, minus, 0);                   // 0 * -1
    check(__LINE__, fast, mul, minus | smallest, 0x3F000000, 0, 0);
    check(__LINE__, 0, mul, minus | smallest, 0x3F000000, 0x80400000, 0);
    check(__LINE__, fast, add, minus | 1, minus, 0, 0);
    check(__LINE__, fast, sub, minus, minus | 1, minus, 0);                 // -0 - 0, where a host has -0 - -0
    check(__LINE__, fast, sub, smallest, 0x00800001, 0, 0);
    // "an intermediate value with the minimum exponent, a fraction of all ones, and a round increment" becomes zero, and not the smallest normal number
    check(__LINE__, fast, mul, 0x20000400, 0x1FFFF800, 0, 0);               // (1 + 2^-13) (1 - 2^-13) 2^-126, a quarter of a unit too small
    check(__LINE__, 0, mul, 0x20000400, 0x1FFFF800, 0x00800000, 0);
    check(__LINE__, fast, mul, 0x3F7FFFFF, 0x00800001, 0x00800000, 0);      // a little more than the smallest: it stays
    // NaN is the default one, positive; a NaN that signals and 0 * infinity are invalid operations
    check(__LINE__, fast, add, 0xFFC12345, one, nan, 0);
    check(__LINE__, fast, add, one, 0x7F800001, nan, kInvalid);
    check(__LINE__, fast, mul, 0, infinite, nan, kInvalid);
    check(__LINE__, fast, nmul, 0, infinite, nan, kInvalid);
    check(__LINE__, fast, mul, 1, infinite, nan, kInvalid);                 // "a subnormal input is treated as a positive zero for detecting an Invalid Operation"
    check(__LINE__, fast, sub, infinite, infinite, nan, kInvalid);
    check(__LINE__, fast, div, 0, minus, nan, kInvalid);
    check(__LINE__, 0, add, 0x7FC00001, 0x7F800002, 0x7FC00002, kInvalid);  // without default NaN the one that signals goes first
    check(__LINE__, 0, sub, one, 0xFFC00003, 0xFFC00003, 0);
    // division by zero, and by what is flushed to it
    check(__LINE__, fast, div, one, minus, minus | infinite, kDivision);
    check(__LINE__, fast, div, one, minus | 1, infinite, kDivision);
    check(__LINE__, fast, div, infinite, 0, infinite, 0);
    // Table 20-6: what overflows
    check(__LINE__, fast | kNearest, mul, largest, 0x40000000, infinite, kOverflow);
    check(__LINE__, fast | kToZero, mul, largest, 0x40000000, largest, kOverflow);
    check(__LINE__, fast | kUp, mul, largest, 0xC0000000, minus | largest, kOverflow);
    check(__LINE__, fast | kDown, mul, largest, 0xC0000000, minus | infinite, kOverflow);
    check(__LINE__, fast | kToZero, add, largest, largest, largest, kOverflow);
    check(__LINE__, fast | kToZero, add, largest, 0x73000000, largest, 0);  // half a unit more is still in range when it is cut off
    check(__LINE__, fast | kNearest, add, largest, 0x73000000, infinite, kOverflow);
    check(__LINE__, fast | kToZero, add, largest, 0, largest, 0);
}

// Constants: the compiler would calculate with them, to the nearest and without flushing, if it saw them.
[[gnu::noinline]] uint32_t constant_third(uint32_t& fpscr) { return uint32_t(word<float>(a32_vdiv(1.0f, 3.0f, fpscr))); }
[[gnu::noinline]] uint32_t times_one(float v, uint32_t& fpscr) { return uint32_t(word<float>(a32_vmul(v, 1.0f, fpscr))); }
[[gnu::noinline]] uint32_t minus_nothing(float v, uint32_t& fpscr) { return uint32_t(word<float>(a32_vsub(v, 0.0f, fpscr))); }
[[gnu::noinline]] uint32_t constant_from_integer(uint32_t& fpscr) { return uint32_t(word<float>(a32_vcvt_from_s32<float>(0x01000001, fpscr))); }
TEST_CASE(constants) {
    uint32_t fpscr = 0, quotient, product, difference, integer;
    {
        const Mode host(g_core.c, kFlush | kDefaultNan | kToZero);
        fpscr = kFlush | kDefaultNan | kToZero;
        quotient = constant_third(fpscr);
        product = times_one(number<float>(0x80000001), fpscr);
        difference = minus_nothing(number<float>(0x80400000), fpscr);
        integer = constant_from_integer(fpscr);
    }
    CHECK_EQ(quotient, 0x3EAAAAAAu);
    CHECK_EQ(product, 0u);
    CHECK_EQ(difference, 0u);
    CHECK_EQ(integer, 0x4B800000u);
    { const Mode host(g_core.c, kUp); fpscr = kUp; quotient = constant_third(fpscr); integer = constant_from_integer(fpscr); }
    CHECK_EQ(quotient, 0x3EAAAAABu);
    CHECK_EQ(integer, 0x4B800001u);
}
// The same operation on the same constants in one function, with a change of mode between them, as a program does that saves and restores FPSCR: two results.
[[gnu::noinline]] void thirds(A32Context& c, uint32_t (&out)[4]) {
    uint32_t n = 0;
    for (const uint32_t rounding : {kUp, kDown}) {
        a32_set_fpscr(c, kFlush | kDefaultNan | rounding);
        out[n++] = uint32_t(word<float>(a32_vdiv(1.0f, 3.0f, c.fpscr)));
        out[n++] = uint32_t(word<float>(a32_vcvt_from_s32<float>(0x01000001, c.fpscr)));
    }
    a32_set_fpscr(c, 0);
}
TEST_CASE(constants_in_two_modes) {
    uint32_t got[4];
    thirds(g_core.c, got);
    CHECK_EQ(got[0], 0x3EAAAAABu);
    CHECK_EQ(got[1], 0x4B800001u);
    CHECK_EQ(got[2], 0x3EAAAAAAu);
    CHECK_EQ(got[3], 0x4B800000u);
}
TEST_CASE(status_register) {
    A32Context& c = g_core.c;
    a32_set_fpscr(c, 0xFFFFFFFF & kA32FpscrBits);                           // what the text writes for vmsr
    const uint32_t kept = c.fpscr;
    a32_set_fpscr(c, 0);
    CHECK_EQ(kept, 0xF3F79F9Fu);
}

TEST_MAIN_BEGIN
RUN(single);
RUN(double_);
RUN(square_roots);
RUN(sign_bits);
RUN(by_hand);
RUN(constants);
RUN(constants_in_two_modes);
RUN(status_register);
TEST_MAIN_END
