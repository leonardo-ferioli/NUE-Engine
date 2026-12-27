// The VEX forms: how a helper of the SSE families becomes one, and what only AVX and F16C have. Written with src/legacy/x64/recomp/emit_avx.cpp and
// emit_avx_moves.cpp; what is covered and where it differs from the processor: src/legacy/x64/recomp/notes/avx.md. Included by x64_context.h, after the headers
// of the SSE families.
//
// Two rules make a VEX form another instruction than the legacy one of the same name:
//   - every bit of the destination above what it computes becomes 0, where a legacy one leaves bits 128 to 255 as they were;
//   - what it does not compute below bit 128 (a scalar one) comes from the first source, not from the destination.
// Both follow from working on a temporary: t = a; helper(t, b); d = t, with t's upper half zero from the start. A form of 256 bits is two such temporaries, one
// per half. The destination is written last, so it may be any of the sources.
//
// x64_permilps, x64_permilpd and x64_cvtph2ps have a shape of lane_ops.h and know the lower half only; every other function here writes the whole destination.
#ifndef NUE_LEGACY_X64_AVX_H
#define NUE_LEGACY_X64_AVX_H

#include "x64_simd.h"
#include "x64_sse_packed.h"
#include "x64_sse_scalar.h"

// ---------------------------------------------------------------------------------------------------- halves
// One half of a register as the lower half of a V256 whose upper half is zero: what the helpers of the SSE families work on. The compiler sees through it: an
// addition of 256 bits becomes two loads, two additions and two stores, on x86-64 and on ARM64.
template <unsigned n> X64_INLINE V256 x64_half(const V256& v) {
    static_assert(n < 2);
    V256 r{};
    x64_set_i(r, simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(v.b + 16 * n)));
    return r;
}
X64_INLINE void x64_set_halves(V256& d, const V256& low, const V256& high) {     // from the lower half of each
    const simde__m128i l = x64_i(low), h = x64_i(high);
    x64_set_i(d, l);
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(d.b + 16), h);
}

// ---------------------------------------------------------------------------------------------------- the VEX form of a lane instruction
// The function is a template argument, so that the call is a direct one: x64_vex256<x64_shufpd<0x5>, x64_shufpd<0x1>>(c.v[0], c.v[1], c.v[2]). A form of 256
// bits takes one for each half: they differ where the immediate has bits for every element.
using X64LaneFunction = void(V256& d, const V256& s);
using X64ShiftFunction = void(V256& d);
using X64BlendFunction = void(V256& d, const V256& s, const V256& mask);

template <X64LaneFunction* op> X64_INLINE void x64_vex128(V256& d, const V256& a, const V256& b) {
    V256 t = x64_half<0>(a);
    op(t, b);
    d = t;
}
template <X64LaneFunction* low, X64LaneFunction* high> X64_INLINE void x64_vex256(V256& d, const V256& a, const V256& b) {
    V256 t = x64_half<0>(a), u = x64_half<1>(a);
    low(t, b);
    high(u, x64_half<1>(b));
    x64_set_halves(d, t, u);
}
template <X64LaneFunction* op> X64_INLINE void x64_vex128_unary(V256& d, const V256& s) {
    V256 t{};
    op(t, s);
    d = t;
}
template <X64LaneFunction* low, X64LaneFunction* high> X64_INLINE void x64_vex256_unary(V256& d, const V256& s) {
    V256 t{}, u{};
    low(t, s);
    high(u, x64_half<1>(s));
    x64_set_halves(d, t, u);
}
template <X64ShiftFunction* op> X64_INLINE void x64_vex128_shift(V256& d, const V256& a) {
    V256 t = x64_half<0>(a);
    op(t);
    d = t;
}
template <X64BlendFunction* op> X64_INLINE void x64_vblendv128(V256& d, const V256& a, const V256& b, const V256& mask) {
    V256 t = x64_half<0>(a);
    op(t, b, mask);
    d = t;
}
template <X64BlendFunction* op> X64_INLINE void x64_vblendv256(V256& d, const V256& a, const V256& b, const V256& mask) {
    V256 t = x64_half<0>(a), u = x64_half<1>(a);
    op(t, b, mask);
    op(u, x64_half<1>(b), x64_half<1>(mask));
    x64_set_halves(d, t, u);
}

// ---------------------------------------------------------------------------------------------------- general registers, single elements, flags
X64_INLINE void x64_vmovd(V256& d, uint32_t v) { V256 t{}; x64_set_dword(t, v); d = t; }
X64_INLINE void x64_vmovq(V256& d, uint64_t v) { V256 t{}; x64_set_qword(t, v); d = t; }
template <class S> X64_INLINE void x64_vcvtsi2ss(V256& d, const V256& a, S v) { V256 t = x64_half<0>(a); x64_cvtsi2ss<S>(t, v); d = t; }
template <class S> X64_INLINE void x64_vcvtsi2sd(V256& d, const V256& a, S v) { V256 t = x64_half<0>(a); x64_cvtsi2sd<S>(t, v); d = t; }
template <uint8_t imm> X64_INLINE void x64_vpinsrb(V256& d, const V256& a, uint32_t v) { V256 t = x64_half<0>(a); x64_pinsrb<imm>(t, v); d = t; }
template <uint8_t imm> X64_INLINE void x64_vpinsrw(V256& d, const V256& a, uint32_t v) { V256 t = x64_half<0>(a); x64_pinsrw<imm>(t, v); d = t; }
template <uint8_t imm> X64_INLINE void x64_vpinsrd(V256& d, const V256& a, uint32_t v) { V256 t = x64_half<0>(a); x64_pinsrd<imm>(t, v); d = t; }
template <uint8_t imm> X64_INLINE void x64_vpinsrq(V256& d, const V256& a, uint64_t v) { V256 t = x64_half<0>(a); x64_pinsrq<imm>(t, v); d = t; }

X64_INLINE uint32_t x64_vmovmskps256(const V256& s) { return x64_movmskps(s) | x64_movmskps(x64_half<1>(s)) << 4; }
X64_INLINE uint32_t x64_vmovmskpd256(const V256& s) { return x64_movmskpd(s) | x64_movmskpd(x64_half<1>(s)) << 2; }

// ZF: a and b have no bit in common. CF: a has every bit of b. vtestps and vtestpd look at the sign of each element only.
X64_INLINE void x64_vptest256(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    const V256 high_a = x64_half<1>(a), high_b = x64_half<1>(b);
    x64_test_flags(c, x64_none_of(a, b) && x64_none_of(high_a, high_b), x64_all_of(a, b) && x64_all_of(high_a, high_b), live);
}
X64_INLINE void x64_test_signs(X64Context& c, uint32_t a, uint32_t b, uint32_t live) { x64_test_flags(c, (a & b) == 0, (~a & b) == 0, live); }
X64_INLINE void x64_vtestps128(X64Context& c, const V256& a, const V256& b, uint32_t live) { x64_test_signs(c, x64_movmskps(a), x64_movmskps(b), live); }
X64_INLINE void x64_vtestpd128(X64Context& c, const V256& a, const V256& b, uint32_t live) { x64_test_signs(c, x64_movmskpd(a), x64_movmskpd(b), live); }
X64_INLINE void x64_vtestps256(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    x64_test_signs(c, x64_vmovmskps256(a), x64_vmovmskps256(b), live);
}
X64_INLINE void x64_vtestpd256(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    x64_test_signs(c, x64_vmovmskpd256(a), x64_vmovmskpd256(b), live);
}

// ---------------------------------------------------------------------------------------------------- conversions between elements of different widths
// Of 256 bits. `op` is the helper of 128: two elements from the lower 8 bytes (four from half floats), or two into the lower 8 bytes with zeros above.
template <X64LaneFunction* op> X64_INLINE void x64_vwiden(V256& d, const V256& s) {                 // 16 bytes become 32
    V256 t{}, u{}, upper{};
    x64_set_i(upper, simde_mm_unpackhi_epi64(x64_i(s), x64_i(s)));
    op(t, s);
    op(u, upper);
    x64_set_halves(d, t, u);
}
template <X64LaneFunction* op> X64_INLINE void x64_vnarrow(V256& d, const V256& s) {                // 32 bytes become 16
    V256 t{}, u{}, r{};
    op(t, s);
    op(u, x64_half<1>(s));
    x64_set_i(r, simde_mm_unpacklo_epi64(x64_i(t), x64_i(u)));
    d = r;
}

// ---------------------------------------------------------------------------------------------------- whole halves
template <X64LaneFunction* op> X64_INLINE void x64_vbroadcast(V256& d, const V256& s) { V256 t{}; op(t, s); x64_set_halves(d, t, t); }
template <unsigned n> X64_INLINE void x64_vinsertf128(V256& d, const V256& a, const V256& b) {
    if constexpr (n == 0) x64_set_halves(d, b, x64_half<1>(a));
    else x64_set_halves(d, a, b);
}
// Four bits for each half of the result: which of the four halves of a and b, or, with the highest, zero.
template <unsigned choice> X64_INLINE V256 x64_chosen_half(const V256& a, const V256& b) {
    if constexpr ((choice & 8) != 0) return V256{};
    else return x64_half<choice & 1>((choice & 2) != 0 ? b : a);
}
template <uint8_t imm> X64_INLINE void x64_vperm2f128(V256& d, const V256& a, const V256& b) {
    x64_set_halves(d, x64_chosen_half<(imm & 15)>(a, b), x64_chosen_half<(imm >> 4)>(a, b));
}
X64_INLINE void x64_vzeroupper(X64Context& c) { for (V256& v : c.v) v.q[2] = v.q[3] = 0; }
X64_INLINE void x64_vzeroall(X64Context& c) { for (V256& v : c.v) v = V256{}; }

// ---------------------------------------------------------------------------------------------------- vpermilps, vpermilpd: any element of the same half
// By a register: the lowest two bits of each float's control, and bit 1, not bit 0, of each double's. By an immediate vpermilps is pshufd.
X64_INLINE void x64_permilps(V256& d, const V256& control) {
    // The number of the element in each of its bytes, times four, plus the number of the byte: pshufb.
    const simde__m128i element = simde_mm_and_si128(x64_i(control), simde_mm_set1_epi32(3));
    const simde__m128i spread = simde_mm_shuffle_epi8(element, simde_mm_set_epi8(12, 12, 12, 12, 8, 8, 8, 8, 4, 4, 4, 4, 0, 0, 0, 0));
    x64_set_i(d, simde_mm_shuffle_epi8(x64_i(d), simde_mm_add_epi32(simde_mm_slli_epi32(spread, 2), simde_mm_set1_epi32(0x03020100))));
}
X64_INLINE void x64_permilpd(V256& d, const V256& control) {
    const simde__m128i v = x64_i(d), wanted = simde_mm_set1_epi64x(2);
    const simde__m128i second = simde_mm_cmpeq_epi64(simde_mm_and_si128(x64_i(control), wanted), wanted);
    x64_set_i(d, x64_lanes_choose(second, simde_mm_unpackhi_epi64(v, v), simde_mm_unpacklo_epi64(v, v)));
}
template <uint8_t imm> X64_INLINE void x64_permilpd_imm(V256& d, const V256& s) { x64_set_pd(d, simde_mm_shuffle_pd(x64_pd(s), x64_pd(s), (imm & 3))); }

// ---------------------------------------------------------------------------------------------------- vmaskmovps, vmaskmovpd
// T: uint32_t or uint64_t. An element whose mask has no sign is not touched in memory: it may lie in a page that is not there, or be another thread's. A load
// makes it 0.
template <class T> X64_INLINE bool x64_mask_sign(const V256& mask, unsigned i) {
    if constexpr (sizeof(T) == 4) return mask.s[i] < 0;
    else return mask.sq[i] < 0;
}
template <class T, unsigned count> inline void x64_vmaskmov_load(V256& d, const V256& mask, uint64_t address) {
    V256 r{};
    for (unsigned i = 0; i < count; ++i) {
        if (!x64_mask_sign<T>(mask, i)) continue;
        const T v = x64_load_plain<T>(address + i * sizeof(T));
        std::memcpy(r.b + i * sizeof(T), &v, sizeof v);
    }
    d = r;
}
template <class T, unsigned count> inline void x64_vmaskmov_store(uint64_t address, const V256& mask, const V256& s) {
    for (unsigned i = 0; i < count; ++i) {
        if (!x64_mask_sign<T>(mask, i)) continue;
        T v;
        std::memcpy(&v, s.b + i * sizeof(T), sizeof v);
        x64_store_plain<T>(address + i * sizeof(T), v);
    }
}

// ---------------------------------------------------------------------------------------------------- half floats (F16C)
// With integers, and floats only where the step is exact and its result not subnormal: the processor makes and takes subnormal halves whatever FTZ and DAZ say,
// and the host's mode is the guest's. A subnormal float is zero if DAZ is set, there too. Tried in a model for all halves and most floats: notes/avx.md.

// Four halves, each in 32 bits, to four floats.
X64_INLINE simde__m128i x64_f16_to_floats(simde__m128i h) {
    const simde__m128i m = simde_mm_and_si128(h, simde_mm_set1_epi32(0x7FFF)), sign = simde_mm_slli_epi32(simde_mm_xor_si128(h, m), 16);
    const simde__m128i bias = simde_mm_set1_epi32(112 << 23);                      // 127 - 15
    // Below 0x400 it is m times 2^-24: the number as a float, and then 24 less in its exponent.
    const simde__m128i number = simde_mm_castps_si128(simde_mm_cvtepi32_ps(m));
    const simde__m128i not_zero = simde_mm_cmpgt_epi32(m, simde_mm_setzero_si128());
    const simde__m128i subnormal = simde_mm_and_si128(simde_mm_sub_epi32(number, simde_mm_set1_epi32(24 << 23)), not_zero);
    simde__m128i r = simde_mm_add_epi32(simde_mm_slli_epi32(m, 13), bias);
    // Infinities and NaNs: an exponent of all ones, and a NaN becomes quiet.
    r = simde_mm_add_epi32(r, simde_mm_and_si128(simde_mm_cmpgt_epi32(m, simde_mm_set1_epi32(0x7BFF)), bias));
    r = simde_mm_or_si128(r, simde_mm_and_si128(simde_mm_cmpgt_epi32(m, simde_mm_set1_epi32(0x7C00)), simde_mm_set1_epi32(0x00400000)));
    return simde_mm_or_si128(sign, x64_lanes_choose(simde_mm_cmpgt_epi32(simde_mm_set1_epi32(0x400), m), subnormal, r));
}

// Four floats to four halves, each in 32 bits. mode: nearest (halves to even), down, up, toward zero, as in MXCSR and in the immediate.
X64_INLINE simde__m128i x64_floats_to_f16(simde__m128 v, unsigned mode) {
    const simde__m128i ones = simde_mm_set1_epi32(-1), zero = simde_mm_setzero_si128();
    const simde__m128i bits = simde_mm_castps_si128(v), a = simde_mm_and_si128(bits, simde_mm_set1_epi32(0x7FFFFFFF));
    const simde__m128i sign = simde_mm_and_si128(simde_mm_srli_epi32(bits, 16), simde_mm_set1_epi32(0x8000));
    // How many whole units of the last place of a half it has, and what part of one is left. From 2^-14 on the unit goes with the exponent, below it is 2^-24.
    const simde__m128i below = simde_mm_cmpgt_epi32(simde_mm_set1_epi32(0x38800000), a);
    const simde__m128 scaled = simde_mm_mul_ps(simde_mm_castsi128_ps(a), simde_mm_set1_ps(16777216.0f));
    const simde__m128i few = x64_dwords_toward_zero(scaled);
    const simde__m128 few_left = simde_mm_sub_ps(scaled, simde_mm_cvtepi32_ps(few));
    const simde__m128 many_left = simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_and_si128(a, simde_mm_set1_epi32(0x1FFF))), simde_mm_set1_ps(1.0f / 8192.0f));
    const simde__m128i many = simde_mm_srli_epi32(simde_mm_sub_epi32(a, simde_mm_set1_epi32(112 << 23)), 13);
    const simde__m128i units = x64_lanes_choose(below, few, many);
    const simde__m128 left = simde_mm_castsi128_ps(x64_lanes_choose(below, simde_mm_castps_si128(few_left), simde_mm_castps_si128(many_left)));
    // Which elements go away from zero when they do not fit exactly (-1), and which get one unit more.
    const simde__m128i negative = simde_mm_srai_epi32(bits, 31);
    const simde__m128i away = mode == 0 ? ones : mode == 1 ? negative : mode == 2 ? simde_mm_xor_si128(negative, ones) : zero;
    simde__m128i more;
    if (mode == 0) {
        const simde__m128 middle = simde_mm_set1_ps(0.5f);
        const simde__m128i odd = simde_mm_cmpeq_epi32(simde_mm_and_si128(units, simde_mm_set1_epi32(1)), simde_mm_set1_epi32(1));
        more = simde_mm_or_si128(x64_lanes_less(middle, left), simde_mm_and_si128(x64_lanes_equal(left, middle), odd));
    } else {
        more = simde_mm_and_si128(away, x64_lanes_less(simde_mm_setzero_ps(), left));
    }
    // From 65536 on: infinity or the largest number. Just below, one unit more than the largest number is infinity by itself.
    const simde__m128i limit = simde_mm_sub_epi32(simde_mm_set1_epi32(0x7BFF), away);
    const simde__m128i finite = x64_lanes_choose(simde_mm_cmpgt_epi32(a, simde_mm_set1_epi32(0x477FFFFF)), limit, simde_mm_sub_epi32(units, more));
    // An infinity stays one; a NaN keeps the upper bits of what it carries and becomes quiet.
    const simde__m128i infinity = simde_mm_set1_epi32(0x7F800000);
    simde__m128i special = simde_mm_or_si128(simde_mm_set1_epi32(0x7C00), simde_mm_and_si128(simde_mm_srli_epi32(a, 13), simde_mm_set1_epi32(0x3FF)));
    special = simde_mm_or_si128(special, simde_mm_and_si128(simde_mm_cmpgt_epi32(a, infinity), simde_mm_set1_epi32(0x200)));
    return simde_mm_or_si128(sign, x64_lanes_choose(simde_mm_cmpgt_epi32(infinity, a), finite, special));
}

X64_INLINE void x64_cvtph2ps(V256& d, const V256& s) { x64_set_i(d, x64_f16_to_floats(simde_mm_cvtepu16_epi32(x64_i(s)))); }      // the lower four
X64_INLINE V256 x64_vcvtps2ph128(const V256& s, unsigned mode) {
    V256 r{};
    x64_set_i(r, simde_mm_packus_epi32(x64_floats_to_f16(x64_ps(s), mode), simde_mm_setzero_si128()));
    return r;
}
X64_INLINE V256 x64_vcvtps2ph256(const V256& s, unsigned mode) {
    V256 r{};
    x64_set_i(r, simde_mm_packus_epi32(x64_floats_to_f16(x64_ps(s), mode), x64_floats_to_f16(x64_ps(x64_half<1>(s)), mode)));
    return r;
}

#endif  // NUE_LEGACY_X64_AVX_H
