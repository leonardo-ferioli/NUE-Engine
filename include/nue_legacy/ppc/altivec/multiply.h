// Vector instructions that multiply integers and that add across elements: the ones the Cell has and the Xbox 360 does not. Part of altivec.h.
//
// They work on pairs of elements that make one wider element. Of such a pair the guest's even element, the first one, is the upper half of the wider lane, and the odd
// one the lower half: "even" and "odd" below are the guest's words.
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"

namespace nue::legacy::ppc {

// ---- one element of each pair, widened with zeros or with its sign, as an unsigned lane: products and sums of these go round
inline PPCLanesU16 ppc_veven_u8(PPCVec a) { return a.u16() >> 8; }
inline PPCLanesU16 ppc_vodd_u8(PPCVec a) { return a.u16() & 0xFF; }
inline PPCLanesU16 ppc_veven_s8(PPCVec a) { return (PPCLanesU16)(a.s16() >> 8); }
inline PPCLanesU16 ppc_vodd_s8(PPCVec a) { return (PPCLanesU16)((PPCLanesS16)(a.u16() << 8) >> 8); }
inline PPCLanesU32 ppc_veven_u16(PPCVec a) { return a.u32() >> 16; }
inline PPCLanesU32 ppc_vodd_u16(PPCVec a) { return a.u32() & 0xFFFF; }
inline PPCLanesU32 ppc_veven_s16(PPCVec a) { return (PPCLanesU32)(a.s32() >> 16); }
inline PPCLanesU32 ppc_vodd_s16(PPCVec a) { return (PPCLanesU32)((PPCLanesS32)(a.u32() << 16) >> 16); }
// both added
inline PPCLanesU32 ppc_vpairs_u16(PPCVec a) { return ppc_veven_u16(a) + ppc_vodd_u16(a); }
inline PPCLanesU32 ppc_vpairs_s16(PPCVec a) { return ppc_veven_s16(a) + ppc_vodd_s16(a); }

// ---- products of the even and of the odd elements
inline PPCVec ppc_vmuleub(PPCVec a, PPCVec b) { return ppc_veven_u8(a) * ppc_veven_u8(b); }
inline PPCVec ppc_vmuloub(PPCVec a, PPCVec b) { return ppc_vodd_u8(a) * ppc_vodd_u8(b); }
inline PPCVec ppc_vmulesb(PPCVec a, PPCVec b) { return ppc_veven_s8(a) * ppc_veven_s8(b); }
inline PPCVec ppc_vmulosb(PPCVec a, PPCVec b) { return ppc_vodd_s8(a) * ppc_vodd_s8(b); }
inline PPCVec ppc_vmuleuh(PPCVec a, PPCVec b) { return ppc_veven_u16(a) * ppc_veven_u16(b); }
inline PPCVec ppc_vmulouh(PPCVec a, PPCVec b) { return ppc_vodd_u16(a) * ppc_vodd_u16(b); }
inline PPCVec ppc_vmulesh(PPCVec a, PPCVec b) { return ppc_veven_s16(a) * ppc_veven_s16(b); }
inline PPCVec ppc_vmulosh(PPCVec a, PPCVec b) { return ppc_vodd_s16(a) * ppc_vodd_s16(b); }

// ---- halfwords times halfwords plus halfwords
inline PPCVec ppc_vmladduhm(PPCVec a, PPCVec b, PPCVec c) { return a.u16() * b.u16() + c.u16(); }
// The upper 17 bits of the product, rounded (vmhraddshs) or not, plus c, cut to a halfword.
template <int First> inline PPCLanesU32 ppc_vfour_s16(PPCVec a) {
    return (PPCLanesU32)__builtin_convertvector(__builtin_shufflevector(a.s16(), a.s16(), First, First + 1, First + 2, First + 3), PPCLanesS32);
}
template <int First, uint32_t Round> inline PPCLanesU32 ppc_vhigh_sum(PPCVec a, PPCVec b, PPCVec c) {
    return (PPCLanesU32)((PPCLanesS32)(ppc_vfour_s16<First>(a) * ppc_vfour_s16<First>(b) + Round) >> 15) + ppc_vfour_s16<First>(c);
}
template <uint32_t Round, class S> inline PPCVec ppc_vhigh_sums(S& sat, PPCVec a, PPCVec b, PPCVec c) {
    const PPCVec low = ppc_vhigh_sum<0, Round>(a, b, c), high = ppc_vhigh_sum<4, Round>(a, b, c);
    ppc_vsat(sat, PPCVec(((low.u32() + 0x8000u) | (high.u32() + 0x8000u)) >> 16));
    return simde_mm_packs_epi32(low.i(), high.i());
}
template <class S> inline PPCVec ppc_vmhaddshs(S& sat, PPCVec a, PPCVec b, PPCVec c) { return ppc_vhigh_sums<0>(sat, a, b, c); }
template <class S> inline PPCVec ppc_vmhraddshs(S& sat, PPCVec a, PPCVec b, PPCVec c) { return ppc_vhigh_sums<0x4000>(sat, a, b, c); }

// ---- the products of the elements of a word, added to the word of c
inline PPCVec ppc_vmsumubm(PPCVec a, PPCVec b, PPCVec c) { return ppc_vpairs_u16(ppc_vmuleub(a, b)) + ppc_vpairs_u16(ppc_vmuloub(a, b)) + c.u32(); }
// a is signed and b is not. A product of the two fits a signed halfword.
inline PPCVec ppc_vmsummbm(PPCVec a, PPCVec b, PPCVec c) {
    return ppc_vpairs_s16(ppc_veven_s8(a) * ppc_veven_u8(b)) + ppc_vpairs_s16(ppc_vodd_s8(a) * ppc_vodd_u8(b)) + c.u32();
}
inline PPCVec ppc_vmsumuhm(PPCVec a, PPCVec b, PPCVec c) { return ppc_vmuleuh(a, b).u32() + ppc_vmulouh(a, b).u32() + c.u32(); }
inline PPCVec ppc_vmsumshm(PPCVec a, PPCVec b, PPCVec c) { return ppc_vmulesh(a, b).u32() + ppc_vmulosh(a, b).u32() + c.u32(); }
template <class S> inline PPCVec ppc_vmsumuhs(S& sat, PPCVec a, PPCVec b, PPCVec c) {
    const PPCLanesU32 even = ppc_vmuleuh(a, b).u32(), both = even + ppc_vmulouh(a, b).u32(), all = both + c.u32();
    const PPCVec over = (both < even) | (all < both);                   // one of the two additions went round: nothing here is negative
    ppc_vsat(sat, over);
    return all | over.u32();
}
template <class S> inline PPCVec ppc_vmsumshs(S& sat, PPCVec a, PPCVec b, PPCVec c) {
    // The two products together fit a word but for one case: four factors of -2^15 give 2^31, which looks like -2^31 here. No other sum does, so that one is told apart.
    const PPCLanesU32 both = ppc_vmulesh(a, b).u32() + ppc_vmulosh(a, b).u32(), all = both + c.u32();
    const PPCVec full = both == 0x80000000u, over = c.s32() >= 0;       // 2^31 + c fits when c is negative
    const PPCVec cut = __builtin_elementwise_add_sat((PPCLanesS32)both, c.s32());
    ppc_vsat(sat, ppc_vchoose(full, over, cut.u32() ^ all));
    return ppc_vchoose(full, ppc_vchoose(over, PPCLanesU32{} + 0x7FFFFFFFu, all), cut);
}

// ---- the elements of a word of a, added to the word of b. The sum is cut once, at the end.
template <class S> inline PPCVec ppc_vsum4ubs(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesU32 four = ppc_vpairs_u16(ppc_veven_u8(a) + ppc_vodd_u8(a));
    return ppc_vcut(sat, __builtin_elementwise_add_sat(b.u32(), four), b.u32() + four);
}
template <class S> inline PPCVec ppc_vsum4sbs(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesU32 four = ppc_vpairs_s16(ppc_veven_s8(a) + ppc_vodd_s8(a));
    return ppc_vcut(sat, __builtin_elementwise_add_sat(b.s32(), (PPCLanesS32)four), b.u32() + four);
}
template <class S> inline PPCVec ppc_vsum4shs(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesU32 two = ppc_vpairs_s16(a);
    return ppc_vcut(sat, __builtin_elementwise_add_sat(b.s32(), (PPCLanesS32)two), b.u32() + two);
}
// Two words of a and the second word of b into the second word of each half; four and the last into the last. The other words become 0.
template <class S> inline int32_t ppc_vword(S& sat, int64_t sum) {
    const int32_t cut = sum > INT32_MAX ? INT32_MAX : sum < INT32_MIN ? INT32_MIN : int32_t(sum);
    ppc_vsat(sat, cut != sum);
    return cut;
}
template <class S> inline PPCVec ppc_vsum2sws(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesS32 x = a.s32(), y = b.s32();
    const int32_t second = ppc_vword(sat, int64_t(x[0]) + x[1] + y[0]), first = ppc_vword(sat, int64_t(x[2]) + x[3] + y[2]);
    return PPCLanesS32{second, 0, first, 0};
}
template <class S> inline PPCVec ppc_vsumsws(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesS32 x = a.s32();
    return PPCLanesS32{ppc_vword(sat, int64_t(x[0]) + x[1] + x[2] + x[3] + b.s32()[0]), 0, 0, 0};
}

}  // namespace nue::legacy::ppc
