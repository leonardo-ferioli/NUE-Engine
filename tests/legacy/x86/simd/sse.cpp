// The helpers of sse.h but for conversions and estimates (convert.cpp, estimates.cpp). Arithmetic is compared with the same operation in doubles, rounded once more: 53
// bits are enough for that to be right in every direction. Compares, min and max are compared with an order of integers.
#include "values.hpp"

#include <array>
#include <cmath>
#include <utility>

using namespace simd_test;

namespace {

using Two = X86Xmm (*)(X86Xmm d, X86Xmm s);
struct Arithmetic { const char* name; Two packed, scalar; float (*expected)(float, float); bool one_operand = false; };
const Arithmetic kArithmetic[] = {
    {"add", sse_addps, [](X86Xmm d, X86Xmm s) { return sse_addss(d, s.f[0]); }, [](float a, float b) { return float(double(a) + double(b)); }},
    {"sub", sse_subps, [](X86Xmm d, X86Xmm s) { return sse_subss(d, s.f[0]); }, [](float a, float b) { return float(double(a) - double(b)); }},
    {"mul", sse_mulps, [](X86Xmm d, X86Xmm s) { return sse_mulss(d, s.f[0]); }, [](float a, float b) { return float(double(a) * double(b)); }},
    {"div", sse_divps, [](X86Xmm d, X86Xmm s) { return sse_divss(d, s.f[0]); }, [](float a, float b) { return float(double(a) / double(b)); }},
    {"sqrt", [](X86Xmm, X86Xmm s) { return sse_sqrtps(s); }, [](X86Xmm d, X86Xmm s) { return sse_sqrtss(d, s.f[0]); }, [](float, float b) { return float(std::sqrt(double(b))); }, true},
};
uint32_t expected(const Arithmetic& t, uint32_t a, uint32_t b) {
    if (!t.one_operand && is_nan(a)) return a | 0x00400000;
    if (is_nan(b)) return b | 0x00400000;
    const uint32_t r = bits(t.expected(real(a), real(b)));
    return is_nan(r) ? 0xFFC00000 : r;
}

TEST_CASE(arithmetic) {
    const Operands& o = float_operands();
    const size_t count = o.d.size();
    std::vector<X86Xmm> packed(count), scalar(count), want(count);
    for (const Arithmetic& t : kArithmetic) {
        Compare compare(t.name);
        for (const uint32_t mode : {kNearest, kDown, kUp, kToZero, kFlush, kFlush | 0x6000}) {
            with_mode(mode, [&] {
                for (size_t n = 0; n < count; ++n) {
                    packed[n] = t.packed(o.d[n], o.s[n]);
                    scalar[n] = t.scalar(o.d[n], o.s[n]);
                    for (int k = 0; k < 4; ++k) want[n].u[k] = expected(t, o.d[n].u[k], o.s[n].u[k]);
                }
            });
            for (size_t n = 0; n < count; ++n) {
                const X86Xmm &d = t.one_operand ? o.s[n] : o.d[n], &s = o.s[n], &kept = o.d[n];
                compare(d, s, packed[n], want[n], true);
                compare(d, s, words(scalar[n].u[0], 0, 0, 0), words(want[n].u[0], 0, 0, 0), true);
                compare(d, s, words(0, scalar[n].u[1], scalar[n].u[2], scalar[n].u[3]), words(0, kept.u[1], kept.u[2], kept.u[3]));
            }
        }
    }
}

// The directions and flush-to-zero in numbers, in case both sides above took no notice of them.
TEST_CASE(modes) {
    const X86Xmm one = floats(1, -1, 1, 0x1p-120f), three = floats(3, 3, 0x1p-30f, 0x1p-20f);
    X86Xmm quotient[4] = {}, sum[4] = {}, product[2] = {};
    const uint32_t kModes[4] = {kNearest, kDown, kUp, kToZero};
    for (int n = 0; n < 4; ++n) with_mode(kModes[n], [&] { quotient[n] = sse_divps(one, three); sum[n] = sse_addps(one, three); });
    with_mode(kNearest, [&] { product[0] = sse_mulps(one, three); });
    with_mode(kFlush, [&] { product[1] = sse_mulps(one, three); });
    static constexpr uint32_t kThird[4] = {0x3EAAAAAB, 0x3EAAAAAA, 0x3EAAAAAB, 0x3EAAAAAA}, kMinusThird[4] = {0xBEAAAAAB, 0xBEAAAAAB, 0xBEAAAAAA, 0xBEAAAAAA}, kAbove[4] = {0x3F800000, 0x3F800000, 0x3F800001, 0x3F800000};
    for (int n = 0; n < 4; ++n) CHECK(quotient[n].u[0] == kThird[n] && quotient[n].u[1] == kMinusThird[n] && sum[n].u[2] == kAbove[n]);
    CHECK_EQ(product[0].u[3], 0x00000200u);                                                  // 2^-140
    CHECK_EQ(product[1].u[3], 0u);
}

int64_t place(uint32_t v) { const int64_t size = v & 0x7FFFFFFF; return v >> 31 ? -size : size; }        // of a number among the numbers: 0 and -0 have the same
enum Order { Less, Equal, Greater, Unordered };
Order order(uint32_t a, uint32_t b) { return is_nan(a) || is_nan(b) ? Unordered : place(a) < place(b) ? Less : place(a) > place(b) ? Greater : Equal; }

TEST_CASE(least_and_greatest) {
    const Operands& o = float_operands();
    Compare least("min"), greatest("max");
    for (size_t n = 0; n < o.d.size(); ++n) {
        const X86Xmm &d = o.d[n], &s = o.s[n];
        X86Xmm low = s, high = s;                                                            // unless d is less, or greater, it is s: also for a NaN and for 0 with -0
        for (int k = 0; k < 4; ++k) {
            if (order(d.u[k], s.u[k]) == Less) low.u[k] = d.u[k];
            if (order(d.u[k], s.u[k]) == Greater) high.u[k] = d.u[k];
        }
        least(d, s, sse_minps(d, s), low);
        greatest(d, s, sse_maxps(d, s), high);
        least(d, s, sse_minss(d, s.f[0]), words(low.u[0], d.u[1], d.u[2], d.u[3]));
        greatest(d, s, sse_maxss(d, s.f[0]), words(high.u[0], d.u[1], d.u[2], d.u[3]));
    }
    CHECK(sse_minps(floats(0, -0.0f, 1, 2), floats(-0.0f, 0, 2, 1)).q[0] == 0x0000000080000000u);
}

template <unsigned P> void predicate(const char* name, bool less, bool equal, bool greater, bool unordered) {
    const bool holds[4] = {less, equal, greater, unordered};
    const Operands& o = float_operands();
    Compare compare(name);
    for (size_t n = 0; n < o.d.size(); ++n) {
        const X86Xmm &d = o.d[n], &s = o.s[n];
        X86Xmm want;
        for (int k = 0; k < 4; ++k) want.u[k] = holds[order(d.u[k], s.u[k])] ? 0xFFFFFFFF : 0;
        compare(d, s, sse_cmpps<P>(d, s), want);
        compare(d, s, sse_cmpss<P>(d, s.f[0]), words(want.u[0], d.u[1], d.u[2], d.u[3]));
    }
}
TEST_CASE(predicates) {
    predicate<0>("cmpeq", false, true, false, false);
    predicate<1>("cmplt", true, false, false, false);
    predicate<2>("cmple", true, true, false, false);
    predicate<3>("cmpunord", false, false, false, true);
    predicate<4>("cmpneq", true, false, true, true);
    predicate<5>("cmpnlt", false, true, true, true);
    predicate<6>("cmpnle", false, false, true, true);
    predicate<7>("cmpord", true, true, true, false);
}

TEST_CASE(flags) {
    const Operands& o = float_operands();
    Compare compare("comiss");
    for (size_t n = 0; n < o.d.size(); ++n) {
        static constexpr uint32_t kExpected[4] = {X86_CF, X86_ZF, 0, X86_ZF | X86_PF | X86_CF};
        X86Context ctx = {};
        ctx.eflags = X86_DF;
        X86Flags f{1, 1, 1, 1, 1, 1};
        sse_comiss<X86_ARITHMETIC>(f, o.d[n].f[0], o.s[n].f[0]);
        x86_save_flags(ctx, f);
        compare(o.d[n].u[0], o.s[n].u[0], ctx.eflags, X86_DF | kExpected[order(o.d[n].u[0], o.s[n].u[0])]);
    }
    X86Flags f{0, 1, 1, 0, 1, 1};                                                            // only what is asked for
    sse_comiss<X86_ZF>(f, 1.0f, 1.0f);
    CHECK(f.cf == 0 && f.pf == 1 && f.af == 1 && f.zf == 1 && f.sf == 1 && f.of == 1);
}

TEST_CASE(logic) {
    Compare compare("logic");
    Random random{4};
    for (int n = 0; n < 1000; ++n) {
        const X86Xmm d = any_floats(random), s = any_floats(random);
        X86Xmm both, second, either, one;
        for (int k = 0; k < 16; ++k) {
            const int a = d.b[k], b = s.b[k];
            both.b[k] = second.b[k] = either.b[k] = one.b[k] = 0;
            for (int bit = 1; bit < 256; bit *= 2) {
                const bool x = a / bit % 2, y = b / bit % 2;
                if (x && y) both.b[k] = uint8_t(both.b[k] + bit);
                if (!x && y) second.b[k] = uint8_t(second.b[k] + bit);
                if (x || y) either.b[k] = uint8_t(either.b[k] + bit);
                if (x != y) one.b[k] = uint8_t(one.b[k] + bit);
            }
        }
        compare(d, s, sse_andps(d, s), both);
        compare(d, s, sse_andnps(d, s), second);
        compare(d, s, sse_orps(d, s), either);
        compare(d, s, sse_xorps(d, s), one);
    }
}

template <unsigned Order> X86Xmm shuffled(X86Xmm d, X86Xmm s) { return sse_shufps<Order>(d, s); }
template <size_t... I> constexpr std::array<Two, 256> all_orders(std::index_sequence<I...>) { return {&shuffled<unsigned(I)>...}; }
TEST_CASE(shuffles) {
    static constexpr auto kOrders = all_orders(std::make_index_sequence<256>());
    const X86Xmm d = words(0xD0, 0xFFC00001, 0xD2, 0xD3), s = words(0x50, 0x51, 0x7F800001, 0x53);       // no lane is a number: nothing may change its bits
    Compare compare("shufps");
    for (unsigned order = 0; order < 256; ++order) compare(d, s, kOrders[order](d, s), words(d.u[order % 4], d.u[order / 4 % 4], s.u[order / 16 % 4], s.u[order / 64]));
    compare(d, s, sse_unpcklps(d, s), words(d.u[0], s.u[0], d.u[1], s.u[1]));
    compare(d, s, sse_unpckhps(d, s), words(d.u[2], s.u[2], d.u[3], s.u[3]));
    compare(d, s, sse_low(d, s.q[1]), words(s.u[2], s.u[3], d.u[2], d.u[3]));                 // movhlps
    compare(d, s, sse_high(d, s.q[0]), words(d.u[0], d.u[1], s.u[0], s.u[1]));                // movlhps
    compare(d, s, sse_scalar_bits(d, s.u[2]), words(0x7F800001, d.u[1], d.u[2], d.u[3]));     // movss between registers
    compare(d, s, sse_load_scalar(s.u[2]), words(0x7F800001, 0, 0, 0));                       // movss from memory
}

TEST_CASE(signs) {
    Random random{5};
    for (uint32_t mask = 0; mask < 16; ++mask) {
        for (int again = 0; again < 20; ++again) {
            X86Xmm s = any_floats(random);
            for (unsigned n = 0; n < 4; ++n) s.u[n] = (s.u[n] & 0x7FFFFFFF) | (mask >> n & 1) << 31;
            CHECK_EQ(sse_movmskps(s), mask);
        }
    }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(arithmetic);
RUN(modes);
RUN(least_and_greatest);
RUN(predicates);
RUN(flags);
RUN(logic);
RUN(shuffles);
RUN(signs);
TEST_MAIN_END
