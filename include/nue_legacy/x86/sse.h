// Helpers of generated code: SSE, single precision only. There is no SSE2 on this processor: the tool names an instruction of it and stops.
//
// `ctx.xmm[0] = sse_addps(ctx.xmm[0], X86_LOAD(X86Xmm, a));`: a helper gives the whole new destination, so that a register is written in one piece, also by the
// scalar forms, which keep the upper three lanes. The lanes are clang's vectors, as in mmx.h, with the host's own instruction where the language has none that does
// the same: square roots, float to integer, the sign mask. No load faults for an address that is not a multiple of 16.
//
// Rounding and flush-to-zero are the host's, set by x86_ldmxcsr (x87.h). What is as on the processor, and not as in IEEE 754 or C++:
//   - min and max give the second operand when one is a NaN, and when both are zeros.
//   - float to integer gives 0x80000000 for a NaN and for what does not fit.
//   - 1/x and 1/sqrt(x) ignore the rounding field, take a denormal for 0 and never give one.
//
// Where it differs from the processor:
//   - rcpps, rcpss, rsqrtps and rsqrtss give the float that is nearest to the exact value, on every host. The console looks them up in a table (12 bits are right).
//   - The six exception flags of MXCSR stay as ldmxcsr left them, and an exception that is not masked is not raised.
//   - Of two operands that are NaNs the result may be that of the second one.
//   - arm64: a NaN that an operation makes is 0x7FC00000 and not 0xFFC00000; with flush-to-zero denormal operands are 0 too, and so are results that would round up to
//     2^-126.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/mmx.h"
#include "nue_legacy/x86/ops_arith.h"

#include <bit>

#if defined(__x86_64__) || defined(_M_X64)
#include <emmintrin.h>
#define X86_SSE_HOST 1
#else
#define X86_SSE_HOST 0
#endif

namespace nue::legacy::x86 {

typedef float X86f32x4 __attribute__((vector_size(16)));
typedef float X86f32x2 __attribute__((vector_size(8)));
typedef uint64_t X86u64x2 __attribute__((vector_size(16)));

template <class V> X86_INLINE V sse_lanes(const X86Xmm& v) { return std::bit_cast<V>(v); }
template <class V> X86_INLINE X86Xmm sse_bits(V v) { return std::bit_cast<X86Xmm>(v); }
X86_INLINE X86f32x4 sse_floats(const X86Xmm& v) { return sse_lanes<X86f32x4>(v); }

// ---- moves

X86_INLINE X86Xmm sse_scalar(X86Xmm d, float v) { X86f32x4 r = sse_floats(d); r[0] = v; return sse_bits(r); }                      // lane 0 is v, the others stay
X86_INLINE X86Xmm sse_scalar_bits(X86Xmm d, uint32_t v) { X86u32x4 r = sse_lanes<X86u32x4>(d); r[0] = v; return sse_bits(r); }
X86_INLINE X86Xmm sse_low(X86Xmm d, uint64_t v) { X86u64x2 r = sse_lanes<X86u64x2>(d); r[0] = v; return sse_bits(r); }                 // movlps from memory, movhlps
X86_INLINE X86Xmm sse_high(X86Xmm d, uint64_t v) { X86u64x2 r = sse_lanes<X86u64x2>(d); r[1] = v; return sse_bits(r); }                // movhps from memory, movlhps
X86_INLINE X86Xmm sse_load_scalar(uint32_t v) { return sse_bits(X86u32x4{v, 0, 0, 0}); }                                               // movss from memory clears the rest
X86_INLINE uint32_t sse_movmskps(X86Xmm s) {
#if X86_SSE_HOST
    return uint32_t(_mm_movemask_ps(std::bit_cast<__m128>(s)));
#else
    return s.u[0] >> 31 | s.u[1] >> 31 << 1 | s.u[2] >> 31 << 2 | s.u[3] >> 31 << 3;
#endif
}
template <unsigned Order> X86_INLINE X86Xmm sse_shufps(X86Xmm d, X86Xmm s) {                                                           // two lanes of d, then two of s
    return sse_bits(__builtin_shufflevector(sse_floats(d), sse_floats(s), Order & 3, Order >> 2 & 3, 4 + (Order >> 4 & 3), 4 + (Order >> 6 & 3)));
}
X86_INLINE X86Xmm sse_unpcklps(X86Xmm d, X86Xmm s) { return sse_bits(__builtin_shufflevector(sse_floats(d), sse_floats(s), 0, 4, 1, 5)); }
X86_INLINE X86Xmm sse_unpckhps(X86Xmm d, X86Xmm s) { return sse_bits(__builtin_shufflevector(sse_floats(d), sse_floats(s), 2, 6, 3, 7)); }

// ---- logic

X86_INLINE X86Xmm sse_andps(X86Xmm d, X86Xmm s) { return sse_bits(sse_lanes<X86u64x2>(d) & sse_lanes<X86u64x2>(s)); }
X86_INLINE X86Xmm sse_andnps(X86Xmm d, X86Xmm s) { return sse_bits(~sse_lanes<X86u64x2>(d) & sse_lanes<X86u64x2>(s)); }
X86_INLINE X86Xmm sse_orps(X86Xmm d, X86Xmm s) { return sse_bits(sse_lanes<X86u64x2>(d) | sse_lanes<X86u64x2>(s)); }
X86_INLINE X86Xmm sse_xorps(X86Xmm d, X86Xmm s) { return sse_bits(sse_lanes<X86u64x2>(d) ^ sse_lanes<X86u64x2>(s)); }

// ---- arithmetic

X86_INLINE X86f32x4 sse_square_roots(X86f32x4 v) {
#if X86_SSE_HOST
    return std::bit_cast<X86f32x4>(_mm_sqrt_ps(std::bit_cast<__m128>(v)));                                    // sqrtf() of the C library also looks after errno
#elif __has_builtin(__builtin_elementwise_sqrt)
    return __builtin_elementwise_sqrt(v);
#else
    return X86f32x4{__builtin_sqrtf(v[0]), __builtin_sqrtf(v[1]), __builtin_sqrtf(v[2]), __builtin_sqrtf(v[3])};
#endif
}
X86_INLINE float sse_square_root(float v) {
#if X86_SSE_HOST
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v)));
#elif __has_builtin(__builtin_elementwise_sqrt)
    return __builtin_elementwise_sqrt(v);
#else
    return __builtin_sqrtf(v);
#endif
}
X86_INLINE double sse_square_root(double v) {
#if X86_SSE_HOST
    return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_set_sd(v), _mm_set_sd(v)));
#elif __has_builtin(__builtin_elementwise_sqrt)
    return __builtin_elementwise_sqrt(v);
#else
    return __builtin_sqrt(v);
#endif
}

X86_INLINE X86Xmm sse_addps(X86Xmm d, X86Xmm s) { return sse_bits(sse_floats(d) + sse_floats(s)); }
X86_INLINE X86Xmm sse_subps(X86Xmm d, X86Xmm s) { return sse_bits(sse_floats(d) - sse_floats(s)); }
X86_INLINE X86Xmm sse_mulps(X86Xmm d, X86Xmm s) { return sse_bits(sse_floats(d) * sse_floats(s)); }
X86_INLINE X86Xmm sse_divps(X86Xmm d, X86Xmm s) { return sse_bits(sse_floats(d) / sse_floats(s)); }
X86_INLINE X86Xmm sse_minps(X86Xmm d, X86Xmm s) { const X86f32x4 a = sse_floats(d), b = sse_floats(s); return sse_bits(a < b ? a : b); }      // both compares are false for a
X86_INLINE X86Xmm sse_maxps(X86Xmm d, X86Xmm s) { const X86f32x4 a = sse_floats(d), b = sse_floats(s); return sse_bits(a > b ? a : b); }      // NaN and for 0 with -0
X86_INLINE X86Xmm sse_sqrtps(X86Xmm s) { return sse_bits(sse_square_roots(sse_floats(s))); }

X86_INLINE X86Xmm sse_addss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] + s); }
X86_INLINE X86Xmm sse_subss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] - s); }
X86_INLINE X86Xmm sse_mulss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] * s); }
X86_INLINE X86Xmm sse_divss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] / s); }
X86_INLINE X86Xmm sse_minss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] < s ? d.f[0] : s); }
X86_INLINE X86Xmm sse_maxss(X86Xmm d, float s) { return sse_scalar(d, d.f[0] > s ? d.f[0] : s); }
X86_INLINE X86Xmm sse_sqrtss(X86Xmm d, float s) { return sse_scalar(d, sse_square_root(s)); }

// ---- estimates. They go through a double, and the double becomes a float by its bits: to nearest, in whatever direction the host rounds. Its own error cannot reach the
// result: 1/x of a float is never nearer to the middle between two floats than 16 units of the double, and the one 1/sqrt(x) that is as near as one unit
// (x = 0x403A18E3) comes out right in all four directions. tests/legacy/x86/simd/estimates.cpp has every x.

X86_INLINE float sse_nearest(double v) {
    constexpr uint64_t kBelow = 0x1FFFFFFF;                                                                   // the bits that a float does not have
    const uint64_t b = std::bit_cast<uint64_t>(v);
    return float(std::bit_cast<double>((b + (kBelow >> 1) + (b >> 29 & 1)) & ~kBelow));
}
X86_INLINE float sse_reciprocal(float v) {
    const uint32_t bits = std::bit_cast<uint32_t>(v), size = bits & 0x7FFFFFFF, sign = bits & 0x80000000;
    if (size < 0x00800000) [[unlikely]] return std::bit_cast<float>(sign | 0x7F800000);                      // 0, or a denormal, which counts as 0
    if (size > 0x7E800000 && size <= 0x7F800000) [[unlikely]] return std::bit_cast<float>(sign);             // above 2^126: the result would be a denormal
    return sse_nearest(1.0 / double(v));
}
X86_INLINE float sse_reciprocal_root(float v) {
    const uint32_t bits = std::bit_cast<uint32_t>(v), size = bits & 0x7FFFFFFF;
    if (size < 0x00800000) [[unlikely]] return std::bit_cast<float>((bits & 0x80000000) | 0x7F800000);
    if (bits >= 0x80800000 && bits <= 0xFF800000) [[unlikely]] return std::bit_cast<float>(0xFFC00000u);      // below 0
    return sse_nearest(1.0 / sse_square_root(double(v)));
}
X86_INLINE X86Xmm sse_rcpss(X86Xmm d, float s) { return sse_scalar(d, sse_reciprocal(s)); }
X86_INLINE X86Xmm sse_rsqrtss(X86Xmm d, float s) { return sse_scalar(d, sse_reciprocal_root(s)); }
X86Xmm sse_rcpps(const X86Xmm& s);                                                                            // src/legacy/x86/runtime/simd.cpp
X86Xmm sse_rsqrtps(const X86Xmm& s);

// ---- compares

// The predicate of cmpps and cmpss, 0 to 7: equal, less, less or equal, unordered, and their negations. The processor has no others.
template <unsigned Predicate> X86_INLINE X86Xmm sse_cmpps(X86Xmm d, X86Xmm s) {
    static_assert(Predicate < 8);
    const X86f32x4 a = sse_floats(d), b = sse_floats(s);
    X86s32x4 r;
    if constexpr ((Predicate & 3) == 0) r = a == b;
    else if constexpr ((Predicate & 3) == 1) r = a < b;
    else if constexpr ((Predicate & 3) == 2) r = a <= b;
    else r = (a != a) | (b != b);
    if constexpr (Predicate & 4) r = ~r;
    return sse_bits(r);
}
template <unsigned Predicate> X86_INLINE X86Xmm sse_cmpss(X86Xmm d, float b) {
    static_assert(Predicate < 8);
    const float a = d.f[0];
    bool r;
    if constexpr ((Predicate & 3) == 0) r = a == b;
    else if constexpr ((Predicate & 3) == 1) r = a < b;
    else if constexpr ((Predicate & 3) == 2) r = a <= b;
    else r = __builtin_isunordered(a, b);
    if constexpr (Predicate & 4) r = !r;
    return sse_scalar_bits(d, r ? 0xFFFFFFFFu : 0u);
}
// comiss and ucomiss, which differ only in an exception flag. ZF PF CF: 000 greater, 001 less, 100 equal, 111 when one is a NaN.
template <uint32_t N> X86_INLINE void sse_comiss(X86Flags& f, float a, float b) {
    if constexpr (N & X86_CF) f.cf = !(a >= b);
    if constexpr (N & X86_PF) f.pf = __builtin_isunordered(a, b);
    if constexpr (N & X86_ZF) f.zf = !__builtin_islessgreater(a, b);
    if constexpr (N & X86_AF) f.af = 0;
    if constexpr (N & X86_SF) f.sf = 0;
    if constexpr (N & X86_OF) f.of = 0;
}

// ---- conversions. Those with ps and pi go between an xmm and an mm register, 64 bits of each

X86_INLINE uint32_t sse_float_to_int(float r) { return r >= -0x1p31f && r < 0x1p31f ? uint32_t(int32_t(r)) : 0x80000000u; }      // r is integral, or is cut off
X86_INLINE uint32_t sse_cvttss2si(float s) {
#if X86_SSE_HOST
    return uint32_t(_mm_cvttss_si32(_mm_set_ss(s)));
#else
    return sse_float_to_int(s);
#endif
}
X86_INLINE uint32_t sse_cvtss2si(float s) {                                                                    // in the direction of MXCSR
#if X86_SSE_HOST
    return uint32_t(_mm_cvtss_si32(_mm_set_ss(s)));
#else
    return sse_float_to_int(__builtin_nearbyintf(s));
#endif
}
X86_INLINE uint64_t sse_cvttps2pi(uint64_t s) {
#if X86_SSE_HOST
    return uint64_t(_mm_cvtsi128_si64(_mm_cvttps_epi32(_mm_castsi128_ps(_mm_cvtsi64_si128(int64_t(s))))));
#else
    const X86f32x2 v = mmx_lanes<X86f32x2>(s);
    return uint64_t(sse_cvttss2si(v[1])) << 32 | sse_cvttss2si(v[0]);
#endif
}
X86_INLINE uint64_t sse_cvtps2pi(uint64_t s) {
#if X86_SSE_HOST
    return uint64_t(_mm_cvtsi128_si64(_mm_cvtps_epi32(_mm_castsi128_ps(_mm_cvtsi64_si128(int64_t(s))))));
#else
    const X86f32x2 v = mmx_lanes<X86f32x2>(s);
    return uint64_t(sse_cvtss2si(v[1])) << 32 | sse_cvtss2si(v[0]);
#endif
}
X86_INLINE X86Xmm sse_cvtsi2ss(X86Xmm d, uint32_t s) { return sse_scalar(d, float(int32_t(s))); }
X86_INLINE X86Xmm sse_cvtpi2ps(X86Xmm d, uint64_t s) { return sse_low(d, mmx_bits(__builtin_convertvector(mmx_lanes<X86s32x2>(s), X86f32x2))); }

}  // namespace nue::legacy::x86
