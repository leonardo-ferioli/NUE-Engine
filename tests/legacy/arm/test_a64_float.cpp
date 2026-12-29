// Scalar floating point of 64-bit code without the recompiler: the model in whole numbers (float_exact.h) against known answers and against the floating point of the machine
// that runs the test, and float.h where a compiler could spoil it: numbers that it knows. All other words of float.h go through the recompiler in a64/float/.
#include "a64/float/inputs.hpp"
#include "a64/float/known.hpp"
#include "nue_legacy/arm/a64/float.h"
#include "nue_legacy/arm/a64/integer.h"
#include "nue_legacy/arm/a64/run.hpp"
#include "nue_test.h"

#include <bit>
#include <cfenv>
#include <cmath>
#include <iterator>

using namespace float_test;
using namespace nue::legacy::arm;

static uint64_t bits(float v) { return std::bit_cast<uint32_t>(v); }
static uint64_t bits(double v) { return std::bit_cast<uint64_t>(v); }
static unsigned long long shown(uint64_t v) { return v; }

TEST_CASE(known_answers) {
    for (const Known& k : known()) {
        State s{};
        s.v[1] = k.n, s.v[2] = k.m, s.v[3] = k.a;
        s.x[1] = k.n;
        s.fpcr = k.fpcr;
        step(k.word, s);
        const uint64_t got = result_of(k.word, s);
        const bool right = got == k.result && (k.status == ~0u || s.fpsr == k.status);
        CHECK(right);
        if (!right) std::printf("  %08x of %llx %llx %llx, fpcr %llx: %llx, fpsr %llx, not %llx, %x\n", k.word, shown(k.n), shown(k.m), shown(k.a), shown(k.fpcr), shown(got), shown(s.fpsr), shown(k.result), k.status);
    }
}

// ---- the model against this machine, whose results are those of the standard except for NaN, in all four directions
static const int kDirections[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};                    // as FPCR counts them
static uint32_t host_flags() {
    const int raised = std::fetestexcept(FE_ALL_EXCEPT);
    return (raised & FE_INVALID ? 1 : 0) | (raised & FE_DIVBYZERO ? 2 : 0) | (raised & FE_OVERFLOW ? 4 : 0) | (raised & FE_UNDERFLOW ? 8 : 0) | (raised & FE_INEXACT ? 16 : 0);
}
struct Differences {
    uint32_t count = 0;
    // An x64 processor looks whether a result is too small after it rounded, so it may leave out an underflow that ARM reports, and not the other way round.
    template <class F, class W> void hold(const char* what, F host, uint32_t raised, W model, uint32_t status, uint64_t a, uint64_t b, uint64_t mode) {
        const bool same = (host != host) ? exact::Bits<W>::nan(model) : bits(host) == model;
        const bool flags = (raised & ~8u) == (status & ~8u) && (!(raised & 8) || (status & 8));
        if ((same && flags) || ++count > 10) return;
        std::printf("  %s of %llx %llx, direction %llu: the machine %llx, flags %x; the model %llx, flags %x\n", what, shown(a), shown(b), shown(mode), shown(bits(host)), raised, shown(model), status);
    }
};
template <class F, class W> static void against_host(Differences& d) {
    Random r(sizeof(F) * 31);
    const std::vector<W> edge = edges<W>(false);
    for (uint64_t mode = 0; mode < 4; ++mode) for (int k = 0; k < 60000; ++k) {
        const uint64_t like = r();
        const W a = k % 7 ? near_number<W>(r, like) : edge[r.below(uint32_t(edge.size()))], b = k % 5 ? near_number<W>(r, k % 3 ? like : r()) : edge[r.below(uint32_t(edge.size()))];
        const uint64_t fpcr = mode << 22;
        volatile F x = std::bit_cast<F>(a), y = std::bit_cast<F>(b), result;
        const auto one = [&](const char* what, auto host, auto model) {
            std::fesetround(kDirections[mode]);
            std::feclearexcept(FE_ALL_EXCEPT);
            result = host(x, y);
            const uint32_t raised = host_flags();
            std::fesetround(FE_TONEAREST);
            uint32_t status = 0;
            const W wanted = model(status);
            const F got = result;
            d.hold(what, got, raised, wanted, status, a, b, mode);
        };
        one("add", [](F p, F q) { return p + q; }, [&](uint32_t& s) { return exact::add(a, b, fpcr, s); });
        one("sub", [](F p, F q) { return p - q; }, [&](uint32_t& s) { return exact::sub(a, b, fpcr, s); });
        one("mul", [](F p, F q) { return p * q; }, [&](uint32_t& s) { return exact::mul(a, b, fpcr, s); });
        one("div", [](F p, F q) { return p / q; }, [&](uint32_t& s) { return exact::div(a, b, fpcr, s); });
        one("sqrt", [](F p, F) { return std::sqrt(p); }, [&](uint32_t& s) { return exact::sqrt(a, fpcr, s); });
        const W c = W(b ^ W(r.below(64)));
        volatile F z = std::bit_cast<F>(c);
        if (!mode) {                                                                                       // the library's, and what it raises on its way is its own affair
            const F fused = std::fma(F(x), F(y), F(z));
            uint32_t status = 0;
            const W wanted = exact::madd(a, b, c, fpcr, status);
            d.hold("fma", fused, status, wanted, status, a, b, mode);
        }
    }
}
template <class F, class W> static void integers_against_host(Differences& d) {
    for (uint64_t mode = 0; mode < 4; ++mode) for (const uint64_t v : integers()) {
        volatile int64_t whole = int64_t(v);
        volatile F result;
        std::fesetround(kDirections[mode]);
        std::feclearexcept(FE_ALL_EXCEPT);
        result = F(whole);
        const uint32_t raised = host_flags();
        std::fesetround(FE_TONEAREST);
        uint32_t status = 0;
        const W model = exact::from_integer<W>(v, 0, 64, false, mode << 22, status);
        const F got = result;
        d.hold("scvtf", got, raised, model, status, v, 0, mode);
    }
}
TEST_CASE(model_and_machine) {
    Differences d;
    against_host<float, uint32_t>(d);
    against_host<double, uint64_t>(d);
    integers_against_host<float, uint32_t>(d);
    integers_against_host<double, uint64_t>(d);
    Random r(5);
    for (uint64_t mode = 0; mode < 4; ++mode) for (int k = 0; k < 60000; ++k) {                              // double to single, near all its ends
        const uint64_t a = near_number<uint64_t>(r, 1023 - 155 + r.below(290));
        volatile double x = std::bit_cast<double>(a);
        volatile float result;
        std::fesetround(kDirections[mode]);
        std::feclearexcept(FE_ALL_EXCEPT);
        result = float(x);
        const uint32_t raised = host_flags();
        std::fesetround(FE_TONEAREST);
        uint32_t status = 0;
        const uint32_t model = exact::convert<uint32_t>(a, mode << 22, status);
        const float got = result;
        d.hold("fcvt", got, raised, model, status, a, 0, mode);
    }
    CHECK_EQ(d.count, 0u);
}

// ---- numbers that the compiler knows: it must not calculate with them, or with a number times 1, as if there were no modes
#define UNSEEN __attribute__((noinline)) static
UNSEEN float small_product(A64Context& c) { return a64_fmul_s(c, 1e-20f, 1e-20f); }
UNSEEN float times_one(A64Context& c, float v) { return a64_fmul_s(c, v, 1.0f); }
UNSEEN float plus_zero(A64Context& c, float v) { return a64_fsub_s(c, v, 0.0f); }
UNSEEN double third(A64Context& c) { return a64_fdiv_d(c, 1.0, 3.0); }
UNSEEN double root(A64Context& c) { return a64_fsqrt_d(c, 2.0); }
UNSEEN double fused(A64Context& c) { return a64_fmadd_d(c, 0.1, 0.1, 0.1); }
UNSEEN float narrow(A64Context& c) { return a64_fcvt_s_d(c, 0.1); }
UNSEEN double widen(A64Context& c) { return a64_fcvt_d_s(c, 1e-45f); }
UNSEEN float whole(A64Context& c) { return a64_frint_s(c, 2.5f, kA64ByMode); }
UNSEEN float from_integer(A64Context& c) { return a64_scvtf_s<32>(c, 16777217); }
UNSEEN uint64_t up(A64Context& c) { return a64_fcvts_s<32>(c, 1e-45f, kA64Up); }
UNSEEN uint16_t halved(A64Context& c) { return a64_fcvt_h_s(c, 0.1f); }
UNSEEN float half(A64Context& c) { return a64_fcvt_s_h(c, 0x7C00); }
UNSEEN uint32_t above_zero(A64Context& c) { a64_fcmp_s(c, 1e-45f, 0.0f); return a64_flags(c); }
UNSEEN float larger(A64Context& c) { return a64_fmaxnm_s(c, 1e-45f, __builtin_nanf("")); }

TEST_CASE(constants) {
    static A64Context c;
    static A64Code none;
    static const A64Host host = a64_default_host();
    a64_clear(c, host, none);
    const uint32_t tiny = uint32_t(bits(1e-20f)), least = 1;
    const uint64_t tenth = bits(0.1);
    for (const uint64_t fpcr : modes(true)) {
        a64_set_fpcr(c, fpcr);
        const uint64_t got[] = {bits(small_product(c)), bits(times_one(c, 1e-45f)), bits(plus_zero(c, 1e-45f)), bits(third(c)), bits(root(c)), bits(fused(c)), bits(narrow(c)), bits(widen(c)), bits(whole(c)),
                                bits(from_integer(c)), up(c), halved(c), bits(half(c)), above_zero(c), bits(larger(c))};
        a64_set_fpcr(c, 0);
        uint32_t s = 0;
        const uint64_t wanted[] = {exact::mul(tiny, tiny, fpcr, s), exact::mul(least, 0x3F800000u, fpcr, s), exact::sub(least, 0u, fpcr, s), exact::div(bits(1.0), bits(3.0), fpcr, s), exact::sqrt(bits(2.0), fpcr, s),
                                   exact::madd(tenth, tenth, tenth, fpcr, s), exact::convert<uint32_t>(tenth, fpcr, s), exact::convert<uint64_t>(least, fpcr, s),
                                   exact::round_integral(0x40200000u, exact::rounding_of(fpcr), false, fpcr, s), exact::from_integer<uint32_t>(16777217, 0, 32, false, fpcr, s),
                                   exact::to_integer(least, 0, 32, false, exact::Up, fpcr, s), exact::convert<uint16_t>(uint32_t(bits(0.1f)), fpcr, s), exact::convert<uint32_t>(uint16_t(0x7C00), fpcr, s),
                                   exact::compare(least, 0u, false, fpcr, s), exact::maxnm(least, 0x7FC00000u, fpcr, s)};
        for (size_t k = 0; k < std::size(got); ++k) {
            CHECK(got[k] == wanted[k]);
            if (got[k] != wanted[k]) std::printf("  number %u with fpcr %llx: %llx, not %llx\n", uint32_t(k), shown(fpcr), shown(got[k]), shown(wanted[k]));
        }
    }
}

// Moves carry bits: no NaN is changed, and a register has nothing above its number.
TEST_CASE(moves) {
    const unsigned __int128 full = ~static_cast<unsigned __int128>(0);
    const unsigned __int128 signalling = full << 64 | 0x7FF0000000000001, single = full << 32 | 0xFF800001;
    CHECK(a64_v(a64_d(signalling)) == 0x7FF0000000000001);
    CHECK(a64_v(a64_s(single)) == 0xFF800001);
    CHECK(a64_v(a64_fneg_d(a64_d(signalling))) == 0xFFF0000000000001);
    CHECK(a64_v(a64_fabs_s(a64_s(single))) == 0x7F800001);
    CHECK(a64_v(a64_fneg_s(0.0f)) == 0x80000000);
}

TEST_MAIN_BEGIN
    RUN(known_answers);
    RUN(model_and_machine);
    RUN(constants);
    RUN(moves);
TEST_MAIN_END
