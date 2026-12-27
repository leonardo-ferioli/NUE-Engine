// Packed integer instructions of SSE2 to SSE4.2. Written with src/legacy/x64/recomp/emit_sse_packed_integer.cpp; what is covered, where it differs from the
// processor, and what the VEX forms need: src/legacy/x64/recomp/notes/sse_packed_integer.md. Included by x64_context.h, through x64_sse_packed.h; the shapes of
// the helpers are those of src/legacy/x64/recomp/lane_ops.h.
//
// simde gives the processor's own instruction for each of them on x86-64 and NEON on ARM64, where its answers are the same in all but the shifts by a register
// (x64_shift_operand). Every helper reads its operands before it writes, so they may be one register.
#ifndef NUE_LEGACY_X64_SSE_PACKED_INTEGER_H
#define NUE_LEGACY_X64_SSE_PACKED_INTEGER_H

#include "x64_simd.h"

// ---------------------------------------------------------------------------------------------------- logic
X64_INLINE void x64_pand(V256& d, const V256& s) { x64_set_i(d, simde_mm_and_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pandn(V256& d, const V256& s) { x64_set_i(d, simde_mm_andnot_si128(x64_i(d), x64_i(s))); }                 // ~d & s
X64_INLINE void x64_por(V256& d, const V256& s) { x64_set_i(d, simde_mm_or_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pxor(V256& d, const V256& s) { x64_set_i(d, simde_mm_xor_si128(x64_i(d), x64_i(s))); }

// ---------------------------------------------------------------------------------------------------- sums and differences
X64_INLINE void x64_paddb(V256& d, const V256& s) { x64_set_i(d, simde_mm_add_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddw(V256& d, const V256& s) { x64_set_i(d, simde_mm_add_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddd(V256& d, const V256& s) { x64_set_i(d, simde_mm_add_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddq(V256& d, const V256& s) { x64_set_i(d, simde_mm_add_epi64(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubb(V256& d, const V256& s) { x64_set_i(d, simde_mm_sub_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubw(V256& d, const V256& s) { x64_set_i(d, simde_mm_sub_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubd(V256& d, const V256& s) { x64_set_i(d, simde_mm_sub_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubq(V256& d, const V256& s) { x64_set_i(d, simde_mm_sub_epi64(x64_i(d), x64_i(s))); }
// What does not fit stops at the nearest limit: s with a sign, us without.
X64_INLINE void x64_paddsb(V256& d, const V256& s) { x64_set_i(d, simde_mm_adds_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_adds_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddusb(V256& d, const V256& s) { x64_set_i(d, simde_mm_adds_epu8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_paddusw(V256& d, const V256& s) { x64_set_i(d, simde_mm_adds_epu16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubsb(V256& d, const V256& s) { x64_set_i(d, simde_mm_subs_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_subs_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubusb(V256& d, const V256& s) { x64_set_i(d, simde_mm_subs_epu8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psubusw(V256& d, const V256& s) { x64_set_i(d, simde_mm_subs_epu16(x64_i(d), x64_i(s))); }
// Neighbours: the pairs of d into the lower half, those of s into the upper one; the second of a pair is subtracted from the first.
X64_INLINE void x64_phaddw(V256& d, const V256& s) { x64_set_i(d, simde_mm_hadd_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_phaddd(V256& d, const V256& s) { x64_set_i(d, simde_mm_hadd_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_phaddsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_hadds_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_phsubw(V256& d, const V256& s) { x64_set_i(d, simde_mm_hsub_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_phsubd(V256& d, const V256& s) { x64_set_i(d, simde_mm_hsub_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_phsubsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_hsubs_epi16(x64_i(d), x64_i(s))); }
// (a + b + 1) / 2, without a sign.
X64_INLINE void x64_pavgb(V256& d, const V256& s) { x64_set_i(d, simde_mm_avg_epu8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pavgw(V256& d, const V256& s) { x64_set_i(d, simde_mm_avg_epu16(x64_i(d), x64_i(s))); }
// The smallest negative number is its own negative and its own absolute value. psign: d where s is positive, -d where it is negative, 0 where it is 0.
X64_INLINE void x64_pabsb(V256& d, const V256& s) { x64_set_i(d, simde_mm_abs_epi8(x64_i(s))); }
X64_INLINE void x64_pabsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_abs_epi16(x64_i(s))); }
X64_INLINE void x64_pabsd(V256& d, const V256& s) { x64_set_i(d, simde_mm_abs_epi32(x64_i(s))); }
X64_INLINE void x64_psignb(V256& d, const V256& s) { x64_set_i(d, simde_mm_sign_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psignw(V256& d, const V256& s) { x64_set_i(d, simde_mm_sign_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_psignd(V256& d, const V256& s) { x64_set_i(d, simde_mm_sign_epi32(x64_i(d), x64_i(s))); }

// Sums of absolute differences. psadbw: of the 8 bytes of each half, into its 64 bits. mpsadbw: the 4 bytes of s at imm[1:0] * 4 against 8 places of d in a row,
// the first at imm[2] * 4.
X64_INLINE void x64_psadbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_sad_epu8(x64_i(d), x64_i(s))); }
template <uint8_t imm> X64_INLINE void x64_mpsadbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_mpsadbw_epu8(x64_i(d), x64_i(s), (imm & 7))); }

// ---------------------------------------------------------------------------------------------------- products
// The lower half of each product, or the upper one, with and without a sign.
X64_INLINE void x64_pmullw(V256& d, const V256& s) { x64_set_i(d, simde_mm_mullo_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmulld(V256& d, const V256& s) { x64_set_i(d, simde_mm_mullo_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmulhw(V256& d, const V256& s) { x64_set_i(d, simde_mm_mulhi_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmulhuw(V256& d, const V256& s) { x64_set_i(d, simde_mm_mulhi_epu16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmulhrsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_mulhrs_epi16(x64_i(d), x64_i(s))); }              // (a * b + 0x4000) >> 15
// The whole product of elements 0 and 2.
X64_INLINE void x64_pmuludq(V256& d, const V256& s) { x64_set_i(d, simde_mm_mul_epu32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmuldq(V256& d, const V256& s) { x64_set_i(d, simde_mm_mul_epi32(x64_i(d), x64_i(s))); }
// Two products and their sum. pmaddwd wraps, which only four factors of -32768 do; pmaddubsw stops at the limits, and takes d without a sign and s with one.
X64_INLINE void x64_pmaddwd(V256& d, const V256& s) { x64_set_i(d, simde_mm_madd_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaddubsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_maddubs_epi16(x64_i(d), x64_i(s))); }

// ---------------------------------------------------------------------------------------------------- compares (all ones or all zeros), minimum and maximum
X64_INLINE void x64_pcmpeqb(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpeq_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpeqw(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpeq_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpeqd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpeq_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpeqq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpeq_epi64(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpgtb(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpgt_epi8(x64_i(d), x64_i(s))); }                 // with a sign, all four
X64_INLINE void x64_pcmpgtw(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpgt_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpgtd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpgt_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pcmpgtq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cmpgt_epi64(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminsb(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminsd(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminub(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epu8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminuw(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epu16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pminud(V256& d, const V256& s) { x64_set_i(d, simde_mm_min_epu32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxsb(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxsw(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxsd(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxub(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epu8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxuw(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epu16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pmaxud(V256& d, const V256& s) { x64_set_i(d, simde_mm_max_epu32(x64_i(d), x64_i(s))); }
// The smallest of the eight in element 0, where it was found first in element 1, zeros above.
X64_INLINE void x64_phminposuw(V256& d, const V256& s) { x64_set_i(d, simde_mm_minpos_epu16(x64_i(s))); }

// ---------------------------------------------------------------------------------------------------- shifts
// One count for all elements: the low 64 bits of s, as a number without a sign, or an immediate. A count beyond the width gives 0, or copies of the sign (psra).
X64_INLINE simde__m128i x64_shift_operand(const V256& s) {
#if defined(SIMDE_X86_SSE2_NATIVE)
    return x64_i(s);
#else                                 // simde's srl_epi16, srl_epi32, srl_epi64 and sra_epi16 give the count a sign, and shift to the left by a negative one
    return simde_mm_cvtsi64_si128(static_cast<int64_t>(s.q[0] < 64 ? s.q[0] : 64));
#endif
}
X64_INLINE void x64_psllw(V256& d, const V256& s) { x64_set_i(d, simde_mm_sll_epi16(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_pslld(V256& d, const V256& s) { x64_set_i(d, simde_mm_sll_epi32(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psllq(V256& d, const V256& s) { x64_set_i(d, simde_mm_sll_epi64(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psrlw(V256& d, const V256& s) { x64_set_i(d, simde_mm_srl_epi16(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psrld(V256& d, const V256& s) { x64_set_i(d, simde_mm_srl_epi32(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psrlq(V256& d, const V256& s) { x64_set_i(d, simde_mm_srl_epi64(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psraw(V256& d, const V256& s) { x64_set_i(d, simde_mm_sra_epi16(x64_i(d), x64_shift_operand(s))); }
X64_INLINE void x64_psrad(V256& d, const V256& s) { x64_set_i(d, simde_mm_sra_epi32(x64_i(d), x64_shift_operand(s))); }
template <uint8_t imm> X64_INLINE void x64_psllw_imm(V256& d) { x64_set_i(d, simde_mm_slli_epi16(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_pslld_imm(V256& d) { x64_set_i(d, simde_mm_slli_epi32(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psllq_imm(V256& d) { x64_set_i(d, simde_mm_slli_epi64(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psrlw_imm(V256& d) { x64_set_i(d, simde_mm_srli_epi16(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psrld_imm(V256& d) { x64_set_i(d, simde_mm_srli_epi32(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psrlq_imm(V256& d) { x64_set_i(d, simde_mm_srli_epi64(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psraw_imm(V256& d) { x64_set_i(d, simde_mm_srai_epi16(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psrad_imm(V256& d) { x64_set_i(d, simde_mm_srai_epi32(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_pslldq(V256& d) { x64_set_i(d, simde_mm_slli_si128(x64_i(d), imm)); }               // all 128 bits, by bytes
template <uint8_t imm> X64_INLINE void x64_psrldq(V256& d) { x64_set_i(d, simde_mm_srli_si128(x64_i(d), imm)); }

// ---------------------------------------------------------------------------------------------------- shuffles
// pshufb: byte s & 15 of d, or 0 if the top bit of s is set. pshuflw and pshufhw copy the other half. palignr: 16 bytes of d above s, from byte `imm` on.
X64_INLINE void x64_pshufb(V256& d, const V256& s) { x64_set_i(d, simde_mm_shuffle_epi8(x64_i(d), x64_i(s))); }
template <uint8_t imm> X64_INLINE void x64_pshufd(V256& d, const V256& s) { x64_set_i(d, simde_mm_shuffle_epi32(x64_i(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_pshuflw(V256& d, const V256& s) { x64_set_i(d, simde_mm_shufflelo_epi16(x64_i(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_pshufhw(V256& d, const V256& s) { x64_set_i(d, simde_mm_shufflehi_epi16(x64_i(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_palignr(V256& d, const V256& s) { x64_set_i(d, simde_mm_alignr_epi8(x64_i(d), x64_i(s), imm)); }
X64_INLINE void x64_punpcklbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpacklo_epi8(x64_i(d), x64_i(s))); }            // d0 s0 d1 s1 ...
X64_INLINE void x64_punpcklwd(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpacklo_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpckldq(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpacklo_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpcklqdq(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpacklo_epi64(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpckhbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpackhi_epi8(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpckhwd(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpackhi_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpckhdq(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpackhi_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_punpckhqdq(V256& d, const V256& s) { x64_set_i(d, simde_mm_unpackhi_epi64(x64_i(d), x64_i(s))); }
// Half the width, those of d in the lower half. The sources have a sign, and what does not fit the result stops at its limits: ss with a sign, us without.
X64_INLINE void x64_packsswb(V256& d, const V256& s) { x64_set_i(d, simde_mm_packs_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_packssdw(V256& d, const V256& s) { x64_set_i(d, simde_mm_packs_epi32(x64_i(d), x64_i(s))); }
X64_INLINE void x64_packuswb(V256& d, const V256& s) { x64_set_i(d, simde_mm_packus_epi16(x64_i(d), x64_i(s))); }
X64_INLINE void x64_packusdw(V256& d, const V256& s) { x64_set_i(d, simde_mm_packus_epi32(x64_i(d), x64_i(s))); }
// A set bit takes the element of s; pblendvb looks at the top bit of each byte of the mask: xmm0 in the legacy form, any register in the VEX one.
template <uint8_t imm> X64_INLINE void x64_pblendw(V256& d, const V256& s) { x64_set_i(d, simde_mm_blend_epi16(x64_i(d), x64_i(s), imm)); }
X64_INLINE void x64_pblendvb(V256& d, const V256& s, const V256& mask) { x64_set_i(d, simde_mm_blendv_epi8(x64_i(d), x64_i(s), x64_i(mask))); }

// Two, four or eight times the width, from the lowest elements of s: with their sign, or with zeros.
X64_INLINE void x64_pmovsxbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi8_epi16(x64_i(s))); }
X64_INLINE void x64_pmovsxbd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi8_epi32(x64_i(s))); }
X64_INLINE void x64_pmovsxbq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi8_epi64(x64_i(s))); }
X64_INLINE void x64_pmovsxwd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi16_epi32(x64_i(s))); }
X64_INLINE void x64_pmovsxwq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi16_epi64(x64_i(s))); }
X64_INLINE void x64_pmovsxdq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepi32_epi64(x64_i(s))); }
X64_INLINE void x64_pmovzxbw(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu8_epi16(x64_i(s))); }
X64_INLINE void x64_pmovzxbd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu8_epi32(x64_i(s))); }
X64_INLINE void x64_pmovzxbq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu8_epi64(x64_i(s))); }
X64_INLINE void x64_pmovzxwd(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu16_epi32(x64_i(s))); }
X64_INLINE void x64_pmovzxwq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu16_epi64(x64_i(s))); }
X64_INLINE void x64_pmovzxdq(V256& d, const V256& s) { x64_set_i(d, simde_mm_cvtepu32_epi64(x64_i(s))); }

// ---------------------------------------------------------------------------------------------------- one element, general registers, flags, memory
template <uint8_t imm> X64_INLINE uint32_t x64_pextrb(const V256& s) { return s.b[imm & 15]; }
template <uint8_t imm> X64_INLINE uint32_t x64_pextrw(const V256& s) { return s.w[imm & 7]; }
template <uint8_t imm> X64_INLINE uint32_t x64_pextrd(const V256& s) { return s.u[imm & 3]; }
template <uint8_t imm> X64_INLINE uint64_t x64_pextrq(const V256& s) { return s.q[imm & 1]; }
// Not a write to one element of the union: a load of 16 bytes after a store of one waits for it. Of v the lowest bits count.
template <uint8_t imm> X64_INLINE void x64_pinsrb(V256& d, uint32_t v) { x64_set_i(d, simde_mm_insert_epi8(x64_i(d), static_cast<int8_t>(v), (imm & 15))); }
template <uint8_t imm> X64_INLINE void x64_pinsrw(V256& d, uint32_t v) { x64_set_i(d, simde_mm_insert_epi16(x64_i(d), static_cast<int16_t>(v), (imm & 7))); }
template <uint8_t imm> X64_INLINE void x64_pinsrd(V256& d, uint32_t v) { x64_set_i(d, simde_mm_insert_epi32(x64_i(d), static_cast<int32_t>(v), (imm & 3))); }
template <uint8_t imm> X64_INLINE void x64_pinsrq(V256& d, uint64_t v) { x64_set_i(d, simde_mm_insert_epi64(x64_i(d), static_cast<int64_t>(v), (imm & 1))); }

X64_INLINE uint32_t x64_pmovmskb(const V256& s) { return static_cast<uint32_t>(simde_mm_movemask_epi8(x64_i(s))); }            // the top bit of each byte

// What ptest, and the vtestps and vtestpd of AVX, make of the flags: ZF and CF, and 0 in the others.
X64_INLINE void x64_test_flags(X64Context& c, bool zero, bool carry, uint32_t live) {
    if (live & X64_F_ZF) c.zf = zero;
    if (live & X64_F_CF) c.cf = carry;
    if (live & X64_F_OF) c.of = 0;
    if (live & X64_F_SF) c.sf = 0;
    if (live & X64_F_PF) c.pf = 0;
    if (live & X64_F_AF) c.af = 0;
}
X64_INLINE bool x64_none_of(const V256& a, const V256& b) { return simde_mm_testz_si128(x64_i(a), x64_i(b)) != 0; }            // a & b is 0
X64_INLINE bool x64_all_of(const V256& a, const V256& b) { return simde_mm_testc_si128(x64_i(a), x64_i(b)) != 0; }             // ~a & b is 0: a has every bit of b
X64_INLINE void x64_ptest(X64Context& c, const V256& a, const V256& b, uint32_t live) { x64_test_flags(c, x64_none_of(a, b), x64_all_of(a, b), live); }

// The bytes of v whose top bit is set in the mask. The others are not touched, not even with the value they have: they may be another thread's.
inline void x64_maskmovdqu(uint64_t address, const V256& v, const V256& mask) {
    const uint32_t chosen = x64_pmovmskb(mask);
    if (chosen == 0xFFFF) { x64_vstore(address, v, 16); return; }
    for (unsigned i = 0; i < 16; ++i)
        if (chosen >> i & 1) x64_store_plain<uint8_t>(address + i, v.b[i]);
}

#endif  // NUE_LEGACY_X64_SSE_PACKED_INTEGER_H
