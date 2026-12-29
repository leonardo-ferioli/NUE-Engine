// Floating point, one number at a time: arithmetic with every special value, comparisons, conversions, roundings, sums of products, and numbers as text.
#include "subject.hpp"

namespace {

template <class F> struct Values;
template <> struct Values<double> {
    static constexpr double kEdges[] = {0.0, -0.0, 1.0, -1.0, 0.5, 1.5, 2.5, -2.5, 3.0, 0.1, 1e10, -1e-10, 1e300, 1e-300, 4.9e-324, 2.2250738585072014e-308, 2.225073858507201e-308,
                                        1.7976931348623157e308, __builtin_inf(), -__builtin_inf(), __builtin_nan(""), 4503599627370497.5, 9007199254740993.0};
};
template <> struct Values<float> {
    static constexpr float kEdges[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1.5f, 2.5f, -2.5f, 3.0f, 0.1f, 1e10f, -1e-10f, 1e38f, 1e-38f, 1.4e-45f, 1.17549435e-38f, 1.1754942e-38f, 3.4028235e38f,
                                       __builtin_inff(), -__builtin_inff(), __builtin_nanf(""), 8388609.0f, 16777217.0f};
};

template <class F> NOINLINE F add(F a, F b) { return a + b; }
template <class F> NOINLINE F sub(F a, F b) { return a - b; }
template <class F> NOINLINE F mul(F a, F b) { return a * b; }
template <class F> NOINLINE F div(F a, F b) { return a / b; }
template <class F> NOINLINE F apart(F a, F b, F c) { return a * b + c; }                // two roundings: the subjects are compiled with -ffp-contract=off
template <class F> NOINLINE F fused(F a, F b, F c) { if constexpr (sizeof(F) == 4) return __builtin_fmaf(a, b, c); else return __builtin_fma(a, b, c); }
template <class F> NOINLINE F fused_minus(F a, F b, F c) { if constexpr (sizeof(F) == 4) return __builtin_fmaf(-a, b, c); else return __builtin_fma(-a, b, c); }
template <class F> NOINLINE F root(F a) { if constexpr (sizeof(F) == 4) return __builtin_sqrtf(a); else return __builtin_sqrt(a); }
template <class F> NOINLINE F size_of(F a) { if constexpr (sizeof(F) == 4) return __builtin_fabsf(a); else return __builtin_fabs(a); }
template <class F> NOINLINE F signed_like(F a, F b) { if constexpr (sizeof(F) == 4) return __builtin_copysignf(a, b); else return __builtin_copysign(a, b); }
template <class F> NOINLINE F down(F a) { if constexpr (sizeof(F) == 4) return __builtin_floorf(a); else return __builtin_floor(a); }
template <class F> NOINLINE F up(F a) { if constexpr (sizeof(F) == 4) return __builtin_ceilf(a); else return __builtin_ceil(a); }
template <class F> NOINLINE F to_zero(F a) { if constexpr (sizeof(F) == 4) return __builtin_truncf(a); else return __builtin_trunc(a); }
template <class F> NOINLINE F to_even(F a) { if constexpr (sizeof(F) == 4) return __builtin_rintf(a); else return __builtin_rint(a); }
template <class F> NOINLINE F away(F a) { if constexpr (sizeof(F) == 4) return __builtin_roundf(a); else return __builtin_round(a); }
template <class F> NOINLINE F smaller(F a, F b) { if constexpr (sizeof(F) == 4) return __builtin_fminf(a, b); else return __builtin_fmin(a, b); }
template <class F> NOINLINE F larger(F a, F b) { if constexpr (sizeof(F) == 4) return __builtin_fmaxf(a, b); else return __builtin_fmax(a, b); }
template <class F> NOINLINE F less_or(F a, F b) { return a < b ? a : b; }
template <class F> NOINLINE uint32_t orders(F a, F b) {
    return uint32_t(a < b) | uint32_t(a <= b) << 1 | uint32_t(a > b) << 2 | uint32_t(a >= b) << 3 | uint32_t(a == b) << 4 | uint32_t(a != b) << 5 | uint32_t(!(a < b)) << 6 | uint32_t(!(a >= b)) << 7 |
           uint32_t(__builtin_isunordered(a, b)) << 8 | uint32_t(a > 0) << 9 | uint32_t(b == 0) << 10;
}
template <class F> NOINLINE uint32_t way(F a, F b) {                                    // the same as branches
    if (a < b) return 1;
    if (a == b) return 2;
    if (a > b) return 3;
    return 4;
}

template <class F> void all_of(const char* name) {
    Sum sums, products, quotients, triples, rounded, chosen;
    uint32_t less = 0;
    for (const F a : Values<F>::kEdges) {
        for (const F b : Values<F>::kEdges) {
            sums.add(double(add(a, b)));
            sums.add(double(sub(a, b)));
            products.add(double(mul(a, b)));
            quotients.add(double(div(a, b)));
            less = less * 31 + orders(a, b) + way(a, b);
            chosen.add(double(signed_like(a, b)));
            chosen.add(double(less_or(a, b)));
            if (a != b) chosen.add(double(smaller(a, b))), chosen.add(double(larger(a, b)));             // of 0 and -0 either may come
            for (const F c : Values<F>::kEdges) triples.add(double(apart(a, b, c))), triples.add(double(fused(a, b, c))), triples.add(double(fused_minus(a, b, c)));
        }
        quotients.add(double(root(a)));
        chosen.add(double(size_of(a)));
        for (const F v : {a, F(a * F(0.25)), F(a + F(0.5))}) {
            rounded.add(double(down(v)));
            rounded.add(double(up(v)));
            rounded.add(double(to_zero(v)));
            rounded.add(double(to_even(v)));
            rounded.add(double(away(v)));
        }
    }
    say("%s: sums %lx, products %lx, quotients %lx, of three %lx\n", name, sums.value, products.value, quotients.value, triples.value);
    say("%s: rounded %lx, chosen %lx, orders %x\n", name, rounded.value, chosen.value, less);
}

// ---- conversions, of what fits
NOINLINE uint64_t to_whole(double v) {
    return uint64_t(int64_t(int32_t(v))) + uint64_t(int64_t(v)) * 3 + uint32_t(int64_t(v)) * 5ull + uint64_t(int64_t(int16_t(int32_t(v)))) * 7 + uint64_t(uint64_t(v < 0 ? -v : v)) * 11 +
           uint64_t(uint32_t(v < 0 ? -v : v)) * 13;
}
NOINLINE uint64_t to_whole(float v) { return uint64_t(int64_t(int32_t(v))) + uint64_t(int64_t(v)) * 3 + uint64_t(uint32_t(v < 0 ? -v : v)) * 5; }
NOINLINE double from_whole(int32_t v) { return double(v); }
NOINLINE double from_whole(uint32_t v) { return double(v); }
NOINLINE double from_whole(int64_t v) { return double(v); }
NOINLINE double from_whole(uint64_t v) { return double(v); }
NOINLINE float short_from_whole(int32_t v) { return float(v); }
NOINLINE float short_from_whole(uint32_t v) { return float(v); }
NOINLINE float short_from_whole(int64_t v) { return float(v); }
NOINLINE float short_from_whole(uint64_t v) { return float(v); }
NOINLINE float shorter(double v) { return float(v); }
NOINLINE double longer(float v) { return double(v); }
NOINLINE double with_fraction(int32_t v) { return double(v) / 65536.0; }                // scvtf with a number of fraction bits
NOINLINE int32_t fraction_of(float v) { return int32_t(v * 4096.0f); }

// A number as text with whole numbers alone, as a printf of a console's library does it for small ones.
NOINLINE void text_of(double v, uint32_t digits, char* to) {
    if (v < 0) *to++ = '-', v = -v;
    double whole = __builtin_trunc(v), part = v - whole;
    char turned[24];
    uint32_t count = 0;
    for (uint64_t n = uint64_t(whole); n || !count; n /= 10) turned[count++] = char('0' + n % 10);
    while (count) *to++ = turned[--count];
    *to++ = '.';
    while (digits--) part *= 10, *to++ = char('0' + int32_t(part)), part -= __builtin_trunc(part);
    *to = 0;
}
// Series for the sine and the exponential, as a mathematical library has them.
NOINLINE double sine(double x) {
    const double turns = __builtin_rint(x * 0.15915494309189535), r = __builtin_fma(turns, -6.283185307179586, x), q = r * r;
    double term = r, sum = r;
    for (int n = 1; n < 14; ++n) term *= -q / double(2 * n * (2 * n + 1)), sum += term;
    return sum;
}
NOINLINE float power_of_two(float x) {
    const float n = __builtin_floorf(x), f = x - n;
    float y = 0.0018943794f;
    for (const float k : {0.008989357f, 0.055826318f, 0.24015361f, 0.6931531f, 0.99999994f}) y = y * f + k;
    uint32_t bits;
    __builtin_memcpy(&bits, &y, 4);
    bits += uint32_t(int32_t(n)) << 23;
    __builtin_memcpy(&y, &bits, 4);
    return y;
}

}  // namespace

SUBJECT(numbers) {
    all_of<double>("double");
    all_of<float>("float");
    Sum whole, back;
    Random random(9);
    for (int n = 0; n < 300; ++n) {
        const double v = (int32_t(random.next()) >> (n & 31)) * 0.37;
        whole.add(to_whole(v));
        whole.add(to_whole(float(v)));
        whole.add(uint64_t(int64_t(fraction_of(float(v) / 1048576.0f))));
        const uint64_t w = random.next64() >> (n & 63);
        for (const double d : {from_whole(int32_t(w)), from_whole(uint32_t(w)), from_whole(int64_t(w)), from_whole(w), with_fraction(int32_t(w)), longer(float(v)), double(shorter(v * 1e30)),
                               double(short_from_whole(int32_t(w))), double(short_from_whole(uint32_t(w))), double(short_from_whole(int64_t(w))), double(short_from_whole(w))}) back.add(d);
    }
    say("to whole numbers %lx, from them %lx\n", whole.value, back.value);
    for (const double v : {0.0, 3.14159265358979, -2.5, 1234567.875, 0.001}) {
        char text[64];
        text_of(hidden(v), 9, text);
        say("%s ", text);
    }
    say("\n");
    double total = 0;
    float shorts = 0;
    for (int n = 0; n < 200; ++n) total += sine(n * 0.77) * n, shorts += power_of_two(float(n) * 0.09f - 9.0f);
    say("%f %f %f %f\n", total, double(shorts), sine(1), double(power_of_two(10)));
}
