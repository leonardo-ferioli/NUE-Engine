// VFPv2 as the ARM11 of the Nintendo 3DS computes it, for recompiled code: arithmetic, conversions, comparisons, short vectors, the status register. Written from ARM's
// manual of that processor (DDI 0360F, chapters 16 to 20). src/legacy/arm/a32/emit/VFP.md says what is kept and what is not.
//
// The host computes, in the guest's rounding mode and with its flush to zero (a32_set_fpscr and A32GuestMode of run.hpp see to that), and one look at the *result* tells
// whether host and console can differ about it: NaN, 0, the smallest normal number, the largest one, infinity. Only those go to the functions whose names end in
// `exactly`, which work out what the console says from the operands. So the usual path has no test of FPSCR, and whatever the title writes there holds from then on.
//
// What the console does and no host does by itself:
//   - with flush to zero, a number too small to be normal is +0, whatever its sign, as an operand and as a result. Hosts keep the sign
//   - "too small" is decided before the result is rounded. x64 decides afterwards, and lets numbers through that round up to the smallest normal one
//   - with default NaN, every NaN that comes out of arithmetic is 0x7FC00000. x64 has 0xFFC00000, and hands on the bits of an operand
//   - vmla and its relatives round twice: never compile this with contraction (-ffp-contract=off)
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

#include <bit>
#include <cstdint>
#include <type_traits>
#if defined(__x86_64__)
#include <emmintrin.h>
#endif

namespace nue::legacy::arm {

// ---- FPSCR. Of the cumulative flags these three are kept; the others stay as the guest wrote them
inline constexpr uint32_t kA32InvalidOperation = 1, kA32DivisionByZero = 2, kA32Overflow = 4;
inline constexpr uint32_t kA32FlushToZero = 1u << 24, kA32DefaultNan = 1u << 25, kA32ShortVectors = 7u << 16;
inline constexpr uint32_t kA32FpscrBits = 0xF3F79F9F;           // that the VFP11 has; the others are zero

template <class F> struct A32Format;
template <> struct A32Format<float> { using Word = uint32_t; static constexpr int kFraction = 23, kBias = 127; };
template <> struct A32Format<double> { using Word = uint64_t; static constexpr int kFraction = 52, kBias = 1023; };

template <class F> struct A32Float : A32Format<F> {
    using Word = typename A32Format<F>::Word;
    static constexpr int kFraction = A32Format<F>::kFraction, kBias = A32Format<F>::kBias;
    static constexpr Word kSign = Word(1) << (sizeof(F) * 8 - 1), kSize = kSign - 1;                    // kSize: all bits but the sign
    static constexpr Word kSmallest = Word(1) << kFraction, kInfinity = kSize & ~(kSmallest - 1), kLargest = kInfinity - 1;      // the smallest normal number
    static constexpr Word kQuiet = kSmallest >> 1, kNan = kInfinity | kQuiet;                           // kNan: the default one

    static constexpr Word bits(F v) { return std::bit_cast<Word>(v); }
    static constexpr F value(Word w) { return std::bit_cast<F>(w); }
    static constexpr bool nan(Word w) { return (w & kSize) > kInfinity; }
    static constexpr bool signals(Word w) { return nan(w) && !(w & kQuiet); }
    static constexpr Word operand(Word w, uint32_t fpscr) { return (fpscr & kA32FlushToZero) && (w & kSize) < kSmallest && (w & kSize) ? 0 : w; }
};

// A result with the cumulative flags that it raised.
template <class F> struct A32FloatAnswer { F value; uint32_t flags; };
template <class F> inline F a32_take(const A32FloatAnswer<F>& a, uint32_t& fpscr) { fpscr |= a.flags; return a.value; }

// The compiler calculates with constants by itself, rounds to the nearest when it does, takes x * 1 for x, and an operation for the same as an equal one before it, although
// the guest changed its mode in between. It must not see that an operand is a constant, nor that it is the constant of before: no instruction comes of this, and as it
// reads FPSCR, a change of that lies between the two. Operands that are none come out of the context anew after a change.
template <class T> inline T a32_unknown(T v, const uint32_t& fpscr) {
    if (__builtin_constant_p(v)) {
#if defined(__x86_64__)
        if constexpr (std::is_floating_point_v<T>) __asm__("" : "+x"(v) : "m"(fpscr));
#else
        if constexpr (std::is_floating_point_v<T>) __asm__("" : "+w"(v) : "m"(fpscr));
#endif
        else __asm__("" : "+r"(v) : "m"(fpscr));
    }
    return v;
}

// ---- is the host's result the console's? One comparison each
// Of a product, a quotient, a conversion: everything from the number after the smallest normal one to the one before the largest.
template <class F> constexpr bool a32_plain(F r) {
    using B = A32Float<F>;
    return typename B::Word((B::bits(r) & B::kSize) - (B::kSmallest + 1)) < B::kLargest - (B::kSmallest + 1);
}
// Of a sum of a and b, where b is no number that is flushed to zero, or is added: +0 as well, which is what most sums give that are not plain. -0 is not among them.
template <class F> constexpr bool a32_plain_sum(F r) {
    using B = A32Float<F>;
    using Word = typename B::Word;
    const Word turned = Word(std::rotl(B::bits(r), 1) ^ 1);     // the sign below the rest: 0 is -0, 1 is +0, and upwards by size
    return Word(turned - 1) < Word(2 * B::kLargest - 1);
}
// Of a difference: a small negative number on the right is +0 on the console and -0 here, and 0 - 0 has another sign then.
template <class F> constexpr bool a32_plain_difference(F r) {
    using B = A32Float<F>;
    return typename B::Word((B::bits(r) & B::kSize) - 1) < B::kLargest - 1;
}

// ---- the other results
#define A32_EXACTLY [[gnu::noinline, gnu::cold, gnu::const]]

// With a NaN among the operands. Without default NaN the console's hardware leaves it to its kernel; the rule is that of ARM's architecture: the first that signals, or
// else the first there is, made quiet.
template <class F> constexpr A32FloatAnswer<F> a32_nan(typename A32Float<F>::Word n, typename A32Float<F>::Word m, uint32_t fpscr) {
    using B = A32Float<F>;
    const bool first = B::signals(n), second = B::signals(m);
    const uint32_t flags = first || second ? kA32InvalidOperation : 0;
    if (fpscr & kA32DefaultNan) return {B::value(B::kNan), flags};
    return {B::value((first ? n : second ? m : B::nan(n) ? n : m) | B::kQuiet), flags};
}
// A result r that the host rounded, whose size before that was between 2^exponent and twice as much.
template <class F> constexpr A32FloatAnswer<F> a32_in_range(int exponent, F r, uint32_t fpscr) {
    using B = A32Float<F>;
    if (exponent < 1 - B::kBias && (fpscr & kA32FlushToZero)) return {F(0), 0};
    return {r, exponent > B::kBias || (B::bits(r) & B::kSize) == B::kInfinity ? kA32Overflow : 0};
}
template <class F> struct A32Parts {                            // of a finite number that is not 0: significand / 2^kFraction, from 1 to less than 2, times 2^exponent
    typename A32Float<F>::Word significand;
    int exponent;
    constexpr explicit A32Parts(typename A32Float<F>::Word size) {
        using B = A32Float<F>;
        const int up = size < B::kSmallest ? std::countl_zero(size) - (int(sizeof(F)) * 8 - 1 - B::kFraction) : 0;
        significand = up ? size << up : (size & (B::kSmallest - 1)) | B::kSmallest;
        exponent = (up ? 1 : int(size >> B::kFraction)) - B::kBias - up;
    }
};

template <bool kSubtract, class F> A32_EXACTLY A32FloatAnswer<F> a32_sum_exactly(F a, F b, F r, uint32_t fpscr) {
    using B = A32Float<F>;
    auto n = B::bits(a), m = B::bits(b);
    if (B::nan(n) || B::nan(m)) return a32_nan<F>(n, m, fpscr);
    n = B::operand(n, fpscr);
    m = B::operand(m, fpscr) ^ (kSubtract ? B::kSign : 0);
    const auto x = n & B::kSize, y = m & B::kSize;
    if (x == B::kInfinity || y == B::kInfinity) {
        if (x == y && n != m) return {B::value(B::kNan), kA32InvalidOperation};
        return {B::value(x == B::kInfinity ? n : m), 0};
    }
    if (n == (m ^ B::kSign)) return {B::value((fpscr >> 22 & 3) == 2 ? B::kSign : 0), 0};       // nothing left: +0, or -0 when the guest rounds down
    if (!(B::bits(r) & B::kSize)) return {B::value(n == m ? n : 0), 0};                         // two zeros of one sign, or too little left
    if ((B::bits(r) & B::kSize) == B::kInfinity) return {r, kA32Overflow};
    if ((B::bits(r) & B::kSize) != B::kLargest || (n ^ m) & B::kSign) return {r, 0};
    // The largest number: is it the sum, or what is left of one that is out of range? Halves, because the end of the range has no number. The difference is exact when it matters
    const F half = B::value(typename B::Word(2 * B::kBias) << B::kFraction), big = B::value(x > y ? x : y), small = B::value(x > y ? y : x);
    return {r, F(0.5) * small >= half - F(0.5) * big ? kA32Overflow : 0};
}
// n * m, or -(n * m): `r` has the sign already.
template <bool kNegate, class F> A32_EXACTLY A32FloatAnswer<F> a32_product_exactly(F a, F b, F r, uint32_t fpscr) {
    using B = A32Float<F>;
    auto n = B::bits(a), m = B::bits(b);
    if (B::nan(n) || B::nan(m)) {
        A32FloatAnswer<F> answer = a32_nan<F>(n, m, fpscr);
        if (kNegate && !(fpscr & kA32DefaultNan)) answer.value = B::value(B::bits(answer.value) ^ B::kSign);
        return answer;
    }
    n = B::operand(n, fpscr);
    m = B::operand(m, fpscr);
    const auto sign = (n ^ m ^ (kNegate ? B::kSign : 0)) & B::kSign, x = n & B::kSize, y = m & B::kSize;
    if (x == B::kInfinity || y == B::kInfinity) {
        if (!x || !y) return {B::value(B::kNan), kA32InvalidOperation};
        return {B::value(sign | B::kInfinity), 0};
    }
    if (!x || !y) return {B::value(sign), 0};
    const A32Parts<F> p(x), q(y);
    const unsigned __int128 product = static_cast<unsigned __int128>(p.significand) * q.significand;
    return a32_in_range<F>(p.exponent + q.exponent + int(product >> (2 * B::kFraction + 1)), r, fpscr);
}
template <class F> A32_EXACTLY A32FloatAnswer<F> a32_quotient_exactly(F a, F b, F r, uint32_t fpscr) {
    using B = A32Float<F>;
    auto n = B::bits(a), m = B::bits(b);
    if (B::nan(n) || B::nan(m)) return a32_nan<F>(n, m, fpscr);
    n = B::operand(n, fpscr);
    m = B::operand(m, fpscr);
    const auto sign = (n ^ m) & B::kSign, x = n & B::kSize, y = m & B::kSize;
    if (x == y && (!x || x == B::kInfinity)) return {B::value(B::kNan), kA32InvalidOperation};
    if (x == B::kInfinity) return {B::value(sign | B::kInfinity), 0};
    if (!y) return {B::value(sign | B::kInfinity), kA32DivisionByZero};
    if (!x || y == B::kInfinity) return {B::value(sign), 0};
    const A32Parts<F> p(x), q(y);
    return a32_in_range<F>(p.exponent - q.exponent - int(p.significand < q.significand), r, fpscr);
}
template <class F> A32_EXACTLY A32FloatAnswer<F> a32_root_exactly(F a, F r, uint32_t fpscr) {
    using B = A32Float<F>;
    if (B::nan(B::bits(a))) return a32_nan<F>(B::bits(a), B::bits(a), fpscr);
    const auto n = B::operand(B::bits(a), fpscr);
    if (!(n & B::kSize)) return {B::value(n), 0};               // of -0 as well
    if (n & B::kSign) return {B::value(B::kNan), kA32InvalidOperation};
    return {r, 0};
}
A32_EXACTLY inline A32FloatAnswer<double> a32_wider_exactly(float a, double r, uint32_t fpscr) {
    using B = A32Float<float>;
    using D = A32Float<double>;
    const uint32_t w = B::bits(a), n = B::operand(w, fpscr);
    if (B::nan(w)) {
        const uint32_t flags = B::signals(w) ? kA32InvalidOperation : 0;
        if (fpscr & kA32DefaultNan) return {D::value(D::kNan), flags};
        return {D::value(uint64_t(w & B::kSign) << 32 | D::kNan | uint64_t(w & (B::kQuiet - 1)) << 29), flags};
    }
    return {n & B::kSize ? r : D::value(uint64_t(n) << 32), 0};
}
A32_EXACTLY inline A32FloatAnswer<float> a32_narrower_exactly(double a, float r, uint32_t fpscr) {
    using B = A32Float<float>;
    using D = A32Float<double>;
    const uint64_t w = D::bits(a), n = D::operand(w, fpscr), size = n & D::kSize;
    const uint32_t sign = uint32_t(n >> 32) & B::kSign;
    if (D::nan(w)) {
        const uint32_t flags = D::signals(w) ? kA32InvalidOperation : 0;
        if (fpscr & kA32DefaultNan) return {B::value(B::kNan), flags};
        return {B::value(sign | B::kNan | (uint32_t(w >> 29) & (B::kQuiet - 1))), flags};
    }
    if (!size || size == D::kInfinity) return {B::value(sign | (size ? B::kInfinity : 0)), 0};
    return a32_in_range<float>(A32Parts<double>(size).exponent, r, fpscr);
}

// ---- arithmetic, single and double. The accumulator is the first argument, then n and m
template <bool kSubtract, bool kZeroIsPlain, class F> inline F a32_sum(F a, F b, uint32_t& fpscr) {
    a = a32_unknown(a, fpscr);
    b = a32_unknown(b, fpscr);
    const F r = kSubtract ? a - b : a + b;
    if (kZeroIsPlain ? a32_plain_sum(r) : a32_plain_difference(r)) [[likely]] return r;
    return a32_take(a32_sum_exactly<kSubtract>(a, b, r, fpscr), fpscr);
}
template <class F> inline F a32_vadd(F n, F m, uint32_t& fpscr) { return a32_sum<false, true>(n, m, fpscr); }
template <class F> inline F a32_vsub(F n, F m, uint32_t& fpscr) { return a32_sum<true, false>(n, m, fpscr); }
template <class F> inline F a32_vmul(F n, F m, uint32_t& fpscr) {
    n = a32_unknown(n, fpscr);
    m = a32_unknown(m, fpscr);
    const F r = n * m;
    if (a32_plain(r)) [[likely]] return r;
    return a32_take(a32_product_exactly<false>(n, m, r, fpscr), fpscr);
}
template <class F> inline F a32_vnmul(F n, F m, uint32_t& fpscr) {              // rounded first, then turned round: that is not the same when the guest rounds up or down
    n = a32_unknown(n, fpscr);
    m = a32_unknown(m, fpscr);
    const F r = n * m;
    if (a32_plain(r)) [[likely]] return -r;
    return a32_take(a32_product_exactly<true>(n, m, -r, fpscr), fpscr);
}
template <class F> inline F a32_vdiv(F n, F m, uint32_t& fpscr) {
    n = a32_unknown(n, fpscr);
    m = a32_unknown(m, fpscr);
    const F r = n / m;
    if (a32_plain(r)) [[likely]] return r;
    return a32_take(a32_quotient_exactly(n, m, r, fpscr), fpscr);
}
// Two operations each, the product rounded and flushed before it is added. A product is never a small number that is still to be flushed, so where it stands on the right a
// sum of +0 is plain.
template <class F> inline F a32_vmla(F d, F n, F m, uint32_t& fpscr) { return a32_sum<false, true>(d, a32_vmul(n, m, fpscr), fpscr); }          // d + n * m
template <class F> inline F a32_vmls(F d, F n, F m, uint32_t& fpscr) { return a32_sum<true, true>(d, a32_vmul(n, m, fpscr), fpscr); }           // d - n * m
template <class F> inline F a32_vnmls(F d, F n, F m, uint32_t& fpscr) { return a32_sum<true, false>(a32_vmul(n, m, fpscr), d, fpscr); }         // n * m - d
template <class F> inline F a32_vnmla(F d, F n, F m, uint32_t& fpscr) { return a32_sum<true, false>(a32_vnmul(n, m, fpscr), d, fpscr); }        // -(n * m) - d

template <class F> inline F a32_vsqrt(F m, uint32_t& fpscr) {
    m = a32_unknown(m, fpscr);
    F r;
#if defined(__x86_64__)
    if constexpr (sizeof(F) == 4) r = _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(m)));
    else r = _mm_cvtsd_f64(_mm_sqrt_sd(_mm_set_sd(m), _mm_set_sd(m)));
#else
    if constexpr (sizeof(F) == 4) __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(m));
    else __asm__("fsqrt %d0, %d1" : "=w"(r) : "w"(m));
#endif
    if (a32_plain_sum(r)) [[likely]] return r;
    return a32_take(a32_root_exactly(m, r, fpscr), fpscr);
}
// The bits and no arithmetic: a NaN stays what it is, and nothing is flushed.
template <class F> constexpr F a32_vabs(F m) { return A32Float<F>::value(A32Float<F>::bits(m) & A32Float<F>::kSize); }
template <class F> constexpr F a32_vneg(F m) { return A32Float<F>::value(A32Float<F>::bits(m) ^ A32Float<F>::kSign); }

// ---- conversions
inline double a32_vcvt_f64(float m, uint32_t& fpscr) {
    m = a32_unknown(m, fpscr);
    const double r = m;
    if (a32_plain_sum(r)) [[likely]] return r;
    return a32_take(a32_wider_exactly(m, r, fpscr), fpscr);
}
inline float a32_vcvt_f32(double m, uint32_t& fpscr) {
    m = a32_unknown(m, fpscr);
    const float r = float(m);
    if (a32_plain(r)) [[likely]] return r;
    return a32_take(a32_narrower_exactly(m, r, fpscr), fpscr);
}
template <class F> inline F a32_vcvt_from_s32(uint32_t v, const uint32_t& fpscr) { return F(int32_t(a32_unknown(v, fpscr))); }                  // rounded as the guest says
template <class F> inline F a32_vcvt_from_u32(uint32_t v, const uint32_t& fpscr) { return F(a32_unknown(v, fpscr)); }

// To an integer I. What does not fit becomes the nearest one that does, and NaN 0: an invalid operation, both.
struct A32IntegerAnswer { uint32_t value, flags; };
template <class I> A32_EXACTLY A32IntegerAnswer a32_integer_exactly(double v, bool by_mode, uint32_t fpscr) {
    constexpr int64_t low = std::is_signed_v<I> ? INT32_MIN : 0, high = std::is_signed_v<I> ? INT32_MAX : int64_t(UINT32_MAX);
    if (v != v) return {0, kA32InvalidOperation};
    if (v >= 0x1p33 || v <= -0x1p33) return {uint32_t(v > 0 ? high : low), kA32InvalidOperation};
    int64_t whole = int64_t(v);
    if (by_mode) {
        const double rest = v - double(whole);                  // exact, with the sign of v
        switch (fpscr >> 22 & 3) {
            case 0: if (rest > 0.5 || (rest == 0.5 && (whole & 1))) ++whole; else if (rest < -0.5 || (rest == -0.5 && (whole & 1))) --whole; break;
            case 1: whole += rest > 0; break;
            case 2: whole -= rest < 0; break;
            default: break;
        }
    }
    if (whole >= low && whole <= high) return {uint32_t(whole), 0};
    return {uint32_t(whole < low ? low : high), kA32InvalidOperation};
}
#undef A32_EXACTLY
inline uint32_t a32_take(const A32IntegerAnswer& a, uint32_t& fpscr) { fpscr |= a.flags; return a.value; }

template <class I, class F> inline uint32_t a32_towards_zero(F m, uint32_t& fpscr) {
    m = a32_unknown(m, fpscr);
    if constexpr (std::is_signed_v<I>) {
        if (a32_vabs(m) < F(0x1p31)) [[likely]] return uint32_t(int32_t(m));
    } else if (m > F(-1) && m < F(0x1p32)) [[likely]] return uint32_t(m);
    return a32_take(a32_integer_exactly<I>(double(m), false, fpscr), fpscr);
}
template <class I, class F> inline uint32_t a32_by_mode(F m, uint32_t& fpscr) {
    const double v = a32_unknown(m, fpscr);
    if (std::is_signed_v<I> ? a32_vabs(v) <= 2147483647.0 : v >= 0 && v <= 4294967295.0) [[likely]] {
#if defined(__x86_64__)
        return uint32_t(_mm_cvtsd_si64(_mm_set_sd(v)));
#else
        double whole;
        __asm__("frinti %d0, %d1" : "=w"(whole) : "w"(v));
        return uint32_t(int64_t(whole));
#endif
    }
    return a32_take(a32_integer_exactly<I>(v, true, fpscr), fpscr);
}
template <class F> inline uint32_t a32_vcvt_s32(F m, uint32_t& fpscr) { return a32_towards_zero<int32_t>(m, fpscr); }
template <class F> inline uint32_t a32_vcvt_u32(F m, uint32_t& fpscr) { return a32_towards_zero<uint32_t>(m, fpscr); }
template <class F> inline uint32_t a32_vcvtr_s32(F m, uint32_t& fpscr) { return a32_by_mode<int32_t>(m, fpscr); }
template <class F> inline uint32_t a32_vcvtr_u32(F m, uint32_t& fpscr) { return a32_by_mode<uint32_t>(m, fpscr); }

// ---- comparison: N, Z, C and V of FPSCR. Less 1000, equal 0110, greater 0010, unordered 0011. vcmpe takes every NaN for an invalid operation, vcmp those that signal
template <bool kAnyNan, class F> inline void a32_compare(F d, F m, uint32_t& fpscr) {
    d = a32_unknown(d, fpscr);
    m = a32_unknown(m, fpscr);
    const bool less = d < m, unordered = __builtin_isunordered(d, m);
    fpscr = (fpscr & 0x0FFFFFFF) | uint32_t(less) << 31 | uint32_t(d == m) << 30 | uint32_t(!less) << 29 | uint32_t(unordered) << 28;
    if (unordered) [[unlikely]] {
        using B = A32Float<F>;
        if (kAnyNan || B::signals(B::bits(d)) || B::signals(B::bits(m))) fpscr |= kA32InvalidOperation;
    }
}
template <class F> inline void a32_vcmp(F d, F m, uint32_t& fpscr) { a32_compare<false>(d, m, fpscr); }
template <class F> inline void a32_vcmpe(F d, F m, uint32_t& fpscr) { a32_compare<true>(d, m, fpscr); }

// ---- short vectors: with LEN in FPSCR, an operation whose destination is outside the first bank (8 single registers, 4 double ones) goes over LEN + 1 registers, STRIDE
// apart, round and round in the bank of each operand. An m in the first bank is the same register each time. Each step reads what the ones before it wrote
enum class A32Vfp : uint8_t { Mla, Mls, Nmla, Nmls, Mul, Nmul, Add, Sub, Div, Mov, Abs, Neg, Sqrt };

template <A32Vfp op, class F> inline F a32_vfp([[maybe_unused]] F d, [[maybe_unused]] F n, F m, [[maybe_unused]] uint32_t& fpscr) {
    if constexpr (op == A32Vfp::Mla) return a32_vmla(d, n, m, fpscr);
    else if constexpr (op == A32Vfp::Mls) return a32_vmls(d, n, m, fpscr);
    else if constexpr (op == A32Vfp::Nmla) return a32_vnmla(d, n, m, fpscr);
    else if constexpr (op == A32Vfp::Nmls) return a32_vnmls(d, n, m, fpscr);
    else if constexpr (op == A32Vfp::Mul) return a32_vmul(n, m, fpscr);
    else if constexpr (op == A32Vfp::Nmul) return a32_vnmul(n, m, fpscr);
    else if constexpr (op == A32Vfp::Add) return a32_vadd(n, m, fpscr);
    else if constexpr (op == A32Vfp::Sub) return a32_vsub(n, m, fpscr);
    else if constexpr (op == A32Vfp::Div) return a32_vdiv(n, m, fpscr);
    else if constexpr (op == A32Vfp::Abs) return a32_vabs(m);
    else if constexpr (op == A32Vfp::Neg) return a32_vneg(m);
    else if constexpr (op == A32Vfp::Sqrt) return a32_vsqrt(m, fpscr);
    else return m;
}
// `v` is c.s or c.d, and d, n and m are numbers of registers in it.
template <A32Vfp op, class F> [[gnu::noinline]] void a32_vfp_vector(F* v, uint32_t d, uint32_t n, uint32_t m, uint32_t& fpscr) {
    constexpr uint32_t kBank = sizeof(F) == 4 ? 8 : 4;
    const uint32_t length = (fpscr >> 16 & 7) + 1, stride = (fpscr >> 20 & 3) == 3 ? 2 : 1;             // 1 and 2 of the field are nothing that the console defines
    const auto next = [stride](uint32_t r) { return (r & ~(kBank - 1)) | ((r + stride) & (kBank - 1)); };
    const bool scalar = m < kBank;
    for (uint32_t k = 0; k < length; ++k) {
        v[d] = a32_vfp<op>(v[d], v[n], v[m], fpscr);
        d = next(d);
        n = next(n);
        if (!scalar) m = next(m);
    }
}

}  // namespace nue::legacy::arm

// ---- in generated code
// Does LEN say something? Before every operation whose destination is outside the first bank. A port whose program never writes LEN may say `#define A32_VFP_LEN 0`.
#ifndef A32_VFP_LEN
#define A32_VFP_LEN __builtin_expect((c.fpscr & A32_NS::kA32ShortVectors) != 0, 0)
#endif
#define A32_VMSR(v) A32_NS::a32_set_fpscr(c, (v) & A32_NS::kA32FpscrBits)                       // and the host's mode with it
