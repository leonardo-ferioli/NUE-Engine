// Packed float and double instructions of SSE to SSE4.1. Written with src/legacy/x64/recomp/emit_sse_packed_float.cpp; what is covered, where it differs from
// the processor, and what the VEX forms need: src/legacy/x64/recomp/notes/sse_packed_float.md. Included by x64_context.h, through x64_sse_packed.h; the shapes
// of the helpers are those of src/legacy/x64/recomp/lane_ops.h.
//
// On x86-64 simde gives the processor's own instruction for each of them. On ARM64 it gives NEON, and what it does wrong there (the notes list it) is written
// here. The last branch, for a processor that is neither, goes through simde or one element at a time.
//
// The host's rounding mode is the guest's (x64::apply_mxcsr). Which of two NaNs comes out of a sum is up to the compiler and the host.
#ifndef NUE_LEGACY_X64_SSE_PACKED_FLOAT_H
#define NUE_LEGACY_X64_SSE_PACKED_FLOAT_H

#include "x64_simd.h"
#include "x64_sse_scalar.h"

#if defined(X64_SCALAR_ARM64)
#include <arm_neon.h>
#endif

// ---------------------------------------------------------------------------------------------------- logic: floats and doubles are the same bits
X64_INLINE void x64_andps(V256& d, const V256& s) { x64_set_i(d, simde_mm_and_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_andnps(V256& d, const V256& s) { x64_set_i(d, simde_mm_andnot_si128(x64_i(d), x64_i(s))); }            // ~d & s
X64_INLINE void x64_orps(V256& d, const V256& s) { x64_set_i(d, simde_mm_or_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_xorps(V256& d, const V256& s) { x64_set_i(d, simde_mm_xor_si128(x64_i(d), x64_i(s))); }

// ---------------------------------------------------------------------------------------------------- arithmetic
X64_INLINE void x64_addps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_add_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_subps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_sub_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_mulps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_mul_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_divps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_div_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_sqrtps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_sqrt_ps(x64_ps(s))); }
X64_INLINE void x64_addpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_add_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_subpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_sub_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_mulpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_mul_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_divpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_div_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_sqrtpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_sqrt_pd(x64_pd(s))); }

// Even elements subtract, odd ones add.
X64_INLINE void x64_addsubps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_addsub_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_addsubpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_addsub_pd(x64_pd(d), x64_pd(s))); }

// Neighbours: the pairs of d into the lower half, those of s into the upper one; the second of a pair is subtracted from the first.
X64_INLINE void x64_haddps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_hadd_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_haddpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_hadd_pd(x64_pd(d), x64_pd(s))); }
#if defined(SIMDE_X86_SSE3_NATIVE)
X64_INLINE void x64_hsubps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_hsub_ps(x64_ps(d), x64_ps(s))); }
#else                                 // simde adds the negated number, which changes the sign of a NaN
X64_INLINE void x64_hsubps(V256& d, const V256& s) {
    const simde__m128 a = x64_ps(d), b = x64_ps(s);
    x64_set_ps(d, simde_mm_sub_ps(simde_x_mm_deinterleaveeven_ps(a, b), simde_x_mm_deinterleaveodd_ps(a, b)));
}
#endif
X64_INLINE void x64_hsubpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_hsub_pd(x64_pd(d), x64_pd(s))); }

// ---------------------------------------------------------------------------------------------------- compares, minimum and maximum
X64_INLINE simde__m128i x64_lanes_equal(simde__m128 a, simde__m128 b) { return simde_mm_castps_si128(simde_mm_cmpeq_ps(a, b)); }
X64_INLINE simde__m128i x64_lanes_equal(simde__m128d a, simde__m128d b) { return simde_mm_castpd_si128(simde_mm_cmpeq_pd(a, b)); }
X64_INLINE simde__m128i x64_lanes_less(simde__m128 a, simde__m128 b) { return simde_mm_castps_si128(simde_mm_cmplt_ps(a, b)); }
X64_INLINE simde__m128i x64_lanes_less(simde__m128d a, simde__m128d b) { return simde_mm_castpd_si128(simde_mm_cmplt_pd(a, b)); }
X64_INLINE simde__m128i x64_lanes_less_equal(simde__m128 a, simde__m128 b) { return simde_mm_castps_si128(simde_mm_cmple_ps(a, b)); }
X64_INLINE simde__m128i x64_lanes_less_equal(simde__m128d a, simde__m128d b) { return simde_mm_castpd_si128(simde_mm_cmple_pd(a, b)); }
X64_INLINE simde__m128i x64_lanes_unordered(simde__m128 a, simde__m128 b) { return simde_mm_castps_si128(simde_mm_cmpunord_ps(a, b)); }
X64_INLINE simde__m128i x64_lanes_unordered(simde__m128d a, simde__m128d b) { return simde_mm_castpd_si128(simde_mm_cmpunord_pd(a, b)); }
// The bits of a where the mask has ones, those of b elsewhere.
X64_INLINE simde__m128i x64_lanes_choose(simde__m128i mask, simde__m128i a, simde__m128i b) {
    return simde_mm_or_si128(simde_mm_and_si128(mask, a), simde_mm_andnot_si128(mask, b));
}

// The relation of x64_relation, with its 32 predicates, in each lane: all ones or all zeros. Only the four compares above are asked of simde, whose opposites
// (cmpnlt and the like) are wrong for NaNs.
template <uint8_t predicate, class Lanes> X64_INLINE simde__m128i x64_lanes_relation(Lanes a, Lanes b) {
    constexpr unsigned kind = predicate & 11;
    simde__m128i r;
    bool opposite = (predicate & 4) != 0;
    if constexpr (kind == 0) r = x64_lanes_equal(a, b);
    else if constexpr (kind == 1) r = x64_lanes_less(a, b);
    else if constexpr (kind == 2) r = x64_lanes_less_equal(a, b);
    else if constexpr (kind == 3) r = x64_lanes_unordered(a, b);
    else if constexpr (kind == 8) r = simde_mm_or_si128(x64_lanes_equal(a, b), x64_lanes_unordered(a, b));
    else if constexpr (kind == 9) { r = x64_lanes_less_equal(b, a); opposite = !opposite; }      // not greater or equal
    else if constexpr (kind == 10) { r = x64_lanes_less(b, a); opposite = !opposite; }           // not greater
    else r = simde_mm_setzero_si128();
    return opposite ? simde_mm_xor_si128(r, simde_mm_set1_epi32(-1)) : r;
}
template <uint8_t predicate> X64_INLINE void x64_vcmpps(V256& d, const V256& s) { x64_set_i(d, x64_lanes_relation<predicate>(x64_ps(d), x64_ps(s))); }
template <uint8_t predicate> X64_INLINE void x64_vcmppd(V256& d, const V256& s) { x64_set_i(d, x64_lanes_relation<predicate>(x64_pd(d), x64_pd(s))); }
template <uint8_t imm> X64_INLINE void x64_cmpps(V256& d, const V256& s) { x64_vcmpps<uint8_t(imm & 7)>(d, s); }           // a legacy form looks at three bits
template <uint8_t imm> X64_INLINE void x64_cmppd(V256& d, const V256& s) { x64_vcmppd<uint8_t(imm & 7)>(d, s); }

// Not the minimum and maximum of IEEE 754: the second operand wins when either is a NaN and when both are zeros, whatever their signs.
#if defined(SIMDE_X86_SSE2_NATIVE)
X64_INLINE void x64_minps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_min_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_maxps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_max_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_minpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_min_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_maxpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_max_pd(x64_pd(d), x64_pd(s))); }
#else
X64_INLINE void x64_minps(V256& d, const V256& s) { x64_set_i(d, x64_lanes_choose(x64_lanes_less(x64_ps(d), x64_ps(s)), x64_i(d), x64_i(s))); }
X64_INLINE void x64_maxps(V256& d, const V256& s) { x64_set_i(d, x64_lanes_choose(x64_lanes_less(x64_ps(s), x64_ps(d)), x64_i(d), x64_i(s))); }
X64_INLINE void x64_minpd(V256& d, const V256& s) { x64_set_i(d, x64_lanes_choose(x64_lanes_less(x64_pd(d), x64_pd(s)), x64_i(d), x64_i(s))); }
X64_INLINE void x64_maxpd(V256& d, const V256& s) { x64_set_i(d, x64_lanes_choose(x64_lanes_less(x64_pd(s), x64_pd(d)), x64_i(d), x64_i(s))); }
#endif

// ---------------------------------------------------------------------------------------------------- estimates
// In each lane what rcpss and rsqrtss give here, to the bit (x64_reciprocal, x64_reciprocal_root): the float nearest to 1/x and 1/sqrt(x). A subnormal operand
// counts as zero, and a reciprocal that would be subnormal is zero.
X64_INLINE simde__m128i x64_lanes_tiny(simde__m128i v) {               // zero or subnormal
    return simde_mm_cmplt_epi32(simde_mm_and_si128(v, simde_mm_set1_epi32(0x7FFFFFFF)), simde_mm_set1_epi32(0x00800000));
}
X64_INLINE simde__m128i x64_lanes_infinity(simde__m128i v) {           // with the sign of v
    return simde_mm_or_si128(simde_mm_and_si128(v, simde_mm_set1_epi32(INT32_MIN)), simde_mm_set1_epi32(0x7F800000));
}
X64_INLINE void x64_rcpps(V256& d, const V256& s) {
    const simde__m128i v = x64_i(s), r = simde_mm_castps_si128(simde_mm_div_ps(simde_mm_set1_ps(1.0f), x64_ps(s)));
    const simde__m128i flushed = simde_mm_andnot_si128(simde_mm_and_si128(x64_lanes_tiny(r), simde_mm_set1_epi32(0x7FFFFFFF)), r);     // the sign stays
    x64_set_i(d, x64_lanes_choose(x64_lanes_tiny(v), x64_lanes_infinity(v), flushed));
}
X64_INLINE simde__m128 x64_root_reciprocals(simde__m128 v) {           // of the lower two; the upper two are zero
    return simde_mm_cvtpd_ps(simde_mm_div_pd(simde_mm_set1_pd(1.0), simde_mm_sqrt_pd(simde_mm_cvtps_pd(v))));
}
X64_INLINE void x64_rsqrtps(V256& d, const V256& s) {
    const simde__m128i v = x64_i(s);
    const simde__m128 f = x64_ps(s), r = simde_mm_movelh_ps(x64_root_reciprocals(f), x64_root_reciprocals(simde_mm_movehl_ps(f, f)));
    x64_set_i(d, x64_lanes_choose(x64_lanes_tiny(v), x64_lanes_infinity(v), simde_mm_castps_si128(r)));
}

// ---------------------------------------------------------------------------------------------------- dot products
// imm: bits 4 to 7 say which products are added, the others being +0; bits 0 to 3 which elements get the sum, the others becoming +0. The sum goes in pairs,
// (0 + 1) + (2 + 3): another order rounds differently.
#if defined(SIMDE_X86_SSE4_1_NATIVE)
template <uint8_t imm> X64_INLINE void x64_dpps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_dp_ps(x64_ps(d), x64_ps(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_dppd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_dp_pd(x64_pd(d), x64_pd(s), imm)); }
#else
template <unsigned bits> X64_INLINE simde__m128i x64_lanes_mask() {     // bit 0 is the first of four elements
    return simde_mm_set_epi32((bits & 8) ? -1 : 0, (bits & 4) ? -1 : 0, (bits & 2) ? -1 : 0, (bits & 1) ? -1 : 0);
}
template <uint8_t imm> X64_INLINE void x64_dpps(V256& d, const V256& s) {
    const simde__m128i products = simde_mm_castps_si128(simde_mm_mul_ps(x64_ps(d), x64_ps(s)));
    const simde__m128 taken = simde_mm_castsi128_ps(simde_mm_and_si128(products, x64_lanes_mask<(imm >> 4)>()));
    const simde__m128 pairs = simde_mm_hadd_ps(taken, taken);
    x64_set_i(d, simde_mm_and_si128(simde_mm_castps_si128(simde_mm_hadd_ps(pairs, pairs)), x64_lanes_mask<(imm & 15)>()));
}
template <uint8_t imm> X64_INLINE void x64_dppd(V256& d, const V256& s) {
    // A double is two elements of the mask.
    constexpr unsigned in = (imm & 0x10 ? 3u : 0u) | (imm & 0x20 ? 12u : 0u), out = (imm & 1 ? 3u : 0u) | (imm & 2 ? 12u : 0u);
    const simde__m128i products = simde_mm_castpd_si128(simde_mm_mul_pd(x64_pd(d), x64_pd(s)));
    const simde__m128d taken = simde_mm_castsi128_pd(simde_mm_and_si128(products, x64_lanes_mask<in>()));
    x64_set_i(d, simde_mm_and_si128(simde_mm_castpd_si128(simde_mm_hadd_pd(taken, taken)), x64_lanes_mask<out>()));
}
#endif

// ---------------------------------------------------------------------------------------------------- rounding to a whole number
// imm: bits 0 and 1 are nearest (halves to even), down, up, toward zero; bit 2 takes the mode of MXCSR instead; bit 3 is about a flag nobody keeps.
#if defined(X64_SCALAR_ARM64)
template <uint8_t imm> X64_INLINE float32x4_t x64_lanes_round(float32x4_t v) {
    if constexpr ((imm & 4) != 0) return vrndiq_f32(v);
    else if constexpr ((imm & 3) == 1) return vrndmq_f32(v);
    else if constexpr ((imm & 3) == 2) return vrndpq_f32(v);
    else if constexpr ((imm & 3) == 3) return vrndq_f32(v);
    else return vrndnq_f32(v);
}
template <uint8_t imm> X64_INLINE float64x2_t x64_lanes_round(float64x2_t v) {
    if constexpr ((imm & 4) != 0) return vrndiq_f64(v);
    else if constexpr ((imm & 3) == 1) return vrndmq_f64(v);
    else if constexpr ((imm & 3) == 2) return vrndpq_f64(v);
    else if constexpr ((imm & 3) == 3) return vrndq_f64(v);
    else return vrndnq_f64(v);
}
template <uint8_t imm> X64_INLINE void x64_roundps(V256& d, const V256& s) { vst1q_f32(d.f, x64_lanes_round<imm>(vld1q_f32(s.f))); }
template <uint8_t imm> X64_INLINE void x64_roundpd(V256& d, const V256& s) { vst1q_f64(d.d, x64_lanes_round<imm>(vld1q_f64(s.d))); }
#else
template <uint8_t imm> X64_INLINE void x64_roundps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_round_ps(x64_ps(s), x64_round_mode<imm>)); }
template <uint8_t imm> X64_INLINE void x64_roundpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_round_pd(x64_pd(s), x64_round_mode<imm>)); }
#endif

// ---------------------------------------------------------------------------------------------------- shuffles, blends, single elements: only bits move
// Two elements of d, then two of s; or one and one.
template <uint8_t imm> X64_INLINE void x64_shufps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_shuffle_ps(x64_ps(d), x64_ps(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_shufpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_shuffle_pd(x64_pd(d), x64_pd(s), (imm & 3))); }
X64_INLINE void x64_unpcklps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_unpacklo_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_unpckhps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_unpackhi_ps(x64_ps(d), x64_ps(s))); }
X64_INLINE void x64_unpcklpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_unpacklo_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_unpckhpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_unpackhi_pd(x64_pd(d), x64_pd(s))); }
X64_INLINE void x64_movshdup(V256& d, const V256& s) { x64_set_ps(d, simde_mm_movehdup_ps(x64_ps(s))); }                    // 1 1 3 3
X64_INLINE void x64_movsldup(V256& d, const V256& s) { x64_set_ps(d, simde_mm_moveldup_ps(x64_ps(s))); }                    // 0 0 2 2
X64_INLINE void x64_movddup(V256& d, const V256& s) { x64_set_pd(d, simde_mm_movedup_pd(x64_pd(s))); }                      // looks at the lower 8 bytes only

// A set bit takes the element of s.
template <uint8_t imm> X64_INLINE void x64_blendps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_blend_ps(x64_ps(d), x64_ps(s), (imm & 15))); }
template <uint8_t imm> X64_INLINE void x64_blendpd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_blend_pd(x64_pd(d), x64_pd(s), (imm & 3))); }
// The same by the sign of each element of the mask: xmm0 in the legacy form, any register in the VEX one.
X64_INLINE void x64_blendvps(V256& d, const V256& s, const V256& mask) { x64_set_ps(d, simde_mm_blendv_ps(x64_ps(d), x64_ps(s), x64_ps(mask))); }
X64_INLINE void x64_blendvpd(V256& d, const V256& s, const V256& mask) { x64_set_pd(d, simde_mm_blendv_pd(x64_pd(d), x64_pd(s), x64_pd(mask))); }

// Element imm[7:6] of s goes to element imm[5:4] of d, and then the elements of imm[3:0] become zero. A source in memory is one float, and the instruction does
// not look at imm[7:6]: the emitter clears them.
template <uint8_t imm> X64_INLINE void x64_insertps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_insert_ps(x64_ps(d), x64_ps(s), imm)); }
template <uint8_t imm> X64_INLINE uint32_t x64_extractps(const V256& s) { return s.u[imm & 3]; }

// ---------------------------------------------------------------------------------------------------- conversions
// To integers: 80000000 stands for a NaN and for what does not fit. x64_dwords_of rounds as MXCSR says, x64_dwords_toward_zero cuts off. Two doubles give the
// lower two integers, and zero above them.
#if defined(X64_SCALAR_ARM64)
// ARM's own conversion gives 0 for a NaN and the nearest limit for what does not fit. Those elements are made 0 first, and get their value afterwards.
X64_INLINE simde__m128i x64_whole_to_dwords(float32x4_t v) {
    const uint32x4_t fits = vandq_u32(vcgeq_f32(v, vdupq_n_f32(-2147483648.0f)), vcltq_f32(v, vdupq_n_f32(2147483648.0f)));
    const int32x4_t r = vcvtq_s32_f32(vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(v), fits)));
    return vreinterpretq_s64_u32(vorrq_u32(vreinterpretq_u32_s32(r), vbicq_u32(vdupq_n_u32(0x80000000u), fits)));
}
X64_INLINE simde__m128i x64_whole_to_dwords(float64x2_t v) {           // v has no fraction any more: rounded, -2147483648.5 fits and 2147483647.5 does not
    const uint64x2_t fits = vandq_u64(vcgeq_f64(v, vdupq_n_f64(-2147483648.0)), vcltq_f64(v, vdupq_n_f64(2147483648.0)));
    const int64x2_t r = vcvtq_s64_f64(vreinterpretq_f64_u64(vandq_u64(vreinterpretq_u64_f64(v), fits)));
    const uint32x2_t low = vmovn_u64(vorrq_u64(vreinterpretq_u64_s64(r), vbicq_u64(vdupq_n_u64(0x80000000u), fits)));
    return vreinterpretq_s64_u32(vcombine_u32(low, vdup_n_u32(0)));
}
X64_INLINE simde__m128i x64_dwords_of(simde__m128 v) { return x64_whole_to_dwords(vrndiq_f32(v)); }
X64_INLINE simde__m128i x64_dwords_of(simde__m128d v) { return x64_whole_to_dwords(vrndiq_f64(v)); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128 v) { return x64_whole_to_dwords(vrndq_f32(v)); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128d v) { return x64_whole_to_dwords(vrndq_f64(v)); }
#elif defined(SIMDE_X86_SSE2_NATIVE)
X64_INLINE simde__m128i x64_dwords_of(simde__m128 v) { return simde_mm_cvtps_epi32(v); }
X64_INLINE simde__m128i x64_dwords_of(simde__m128d v) { return simde_mm_cvtpd_epi32(v); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128 v) { return simde_mm_cvttps_epi32(v); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128d v) { return simde_mm_cvttpd_epi32(v); }
#else
template <bool rounded, unsigned count, class F> X64_INLINE simde__m128i x64_each_to_dword(const F* f) {
    V256 r{};
    for (unsigned i = 0; i < count; ++i) r.u[i] = x64_to_integer<uint32_t>(rounded ? std::nearbyint(f[i]) : std::trunc(f[i]));
    return x64_i(r);
}
X64_INLINE simde__m128i x64_dwords_of(simde__m128 v) { V256 t; x64_set_ps(t, v); return x64_each_to_dword<true, 4>(t.f); }
X64_INLINE simde__m128i x64_dwords_of(simde__m128d v) { V256 t; x64_set_pd(t, v); return x64_each_to_dword<true, 2>(t.d); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128 v) { V256 t; x64_set_ps(t, v); return x64_each_to_dword<false, 4>(t.f); }
X64_INLINE simde__m128i x64_dwords_toward_zero(simde__m128d v) { V256 t; x64_set_pd(t, v); return x64_each_to_dword<false, 2>(t.d); }
#endif

// Four and four.
X64_INLINE void x64_cvtdq2ps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_cvtepi32_ps(x64_i(s))); }
X64_INLINE void x64_cvtps2dq(V256& d, const V256& s) { x64_set_i(d, x64_dwords_of(x64_ps(s))); }
X64_INLINE void x64_cvttps2dq(V256& d, const V256& s) { x64_set_i(d, x64_dwords_toward_zero(x64_ps(s))); }
// The lower two of s become two doubles.
X64_INLINE void x64_cvtdq2pd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_cvtepi32_pd(x64_i(s))); }
X64_INLINE void x64_cvtps2pd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_cvtps_pd(x64_ps(s))); }
// Two doubles become the lower two elements, and the upper two are zero.
X64_INLINE void x64_cvtpd2dq(V256& d, const V256& s) { x64_set_i(d, x64_dwords_of(x64_pd(s))); }
X64_INLINE void x64_cvttpd2dq(V256& d, const V256& s) { x64_set_i(d, x64_dwords_toward_zero(x64_pd(s))); }
X64_INLINE void x64_cvtpd2ps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_cvtpd_ps(x64_pd(s))); }

#endif  // NUE_LEGACY_X64_SSE_PACKED_FLOAT_H
