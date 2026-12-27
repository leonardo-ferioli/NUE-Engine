// Vector instructions that work on each integer element by itself, and on bits. Part of altivec.h. Sums that go round are computed on unsigned lanes.
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"

namespace nue::legacy::ppc {

// ---- logic
inline PPCVec ppc_vand(PPCVec a, PPCVec b) { return a.v & b.v; }
inline PPCVec ppc_vandc(PPCVec a, PPCVec b) { return a.v & ~b.v; }
inline PPCVec ppc_vor(PPCVec a, PPCVec b) { return a.v | b.v; }
inline PPCVec ppc_vnor(PPCVec a, PPCVec b) { return ~(a.v | b.v); }
inline PPCVec ppc_vxor(PPCVec a, PPCVec b) { return a.v ^ b.v; }
inline PPCVec ppc_vsel(PPCVec a, PPCVec b, PPCVec c) { return ppc_vchoose(c, b, a); }

// ---- add and subtract
inline PPCVec ppc_vaddubm(PPCVec a, PPCVec b) { return a.u8() + b.u8(); }
inline PPCVec ppc_vadduhm(PPCVec a, PPCVec b) { return a.u16() + b.u16(); }
inline PPCVec ppc_vadduwm(PPCVec a, PPCVec b) { return a.u32() + b.u32(); }
inline PPCVec ppc_vsububm(PPCVec a, PPCVec b) { return a.u8() - b.u8(); }
inline PPCVec ppc_vsubuhm(PPCVec a, PPCVec b) { return a.u16() - b.u16(); }
inline PPCVec ppc_vsubuwm(PPCVec a, PPCVec b) { return a.u32() - b.u32(); }
inline PPCVec ppc_vaddcuw(PPCVec a, PPCVec b) { return (PPCLanesU32)(a.u32() + b.u32() < a.u32()) >> 31; }   // the carry out of each word
inline PPCVec ppc_vsubcuw(PPCVec a, PPCVec b) { return (PPCLanesU32)(a.u32() >= b.u32()) >> 31; }            // 1: nothing was borrowed

template <class S> inline PPCVec ppc_vaddubs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.u8(), b.u8()), a.u8() + b.u8()); }
template <class S> inline PPCVec ppc_vadduhs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.u16(), b.u16()), a.u16() + b.u16()); }
template <class S> inline PPCVec ppc_vadduws(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.u32(), b.u32()), a.u32() + b.u32()); }
template <class S> inline PPCVec ppc_vaddsbs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.s8(), b.s8()), a.u8() + b.u8()); }
template <class S> inline PPCVec ppc_vaddshs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.s16(), b.s16()), a.u16() + b.u16()); }
template <class S> inline PPCVec ppc_vaddsws(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_add_sat(a.s32(), b.s32()), a.u32() + b.u32()); }
template <class S> inline PPCVec ppc_vsububs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.u8(), b.u8()), a.u8() - b.u8()); }
template <class S> inline PPCVec ppc_vsubuhs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.u16(), b.u16()), a.u16() - b.u16()); }
template <class S> inline PPCVec ppc_vsubuws(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.u32(), b.u32()), a.u32() - b.u32()); }
template <class S> inline PPCVec ppc_vsubsbs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.s8(), b.s8()), a.u8() - b.u8()); }
template <class S> inline PPCVec ppc_vsubshs(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.s16(), b.s16()), a.u16() - b.u16()); }
template <class S> inline PPCVec ppc_vsubsws(S& sat, PPCVec a, PPCVec b) { return ppc_vcut(sat, __builtin_elementwise_sub_sat(a.s32(), b.s32()), a.u32() - b.u32()); }

// ---- the average, rounded up. The hosts have it for unsigned bytes and halfwords; signed ones are moved there and back.
inline PPCVec ppc_vavgub(PPCVec a, PPCVec b) { return simde_mm_avg_epu8(a.i(), b.i()); }
inline PPCVec ppc_vavguh(PPCVec a, PPCVec b) { return simde_mm_avg_epu16(a.i(), b.i()); }
inline PPCVec ppc_vavguw(PPCVec a, PPCVec b) { return (a.u32() | b.u32()) - ((a.u32() ^ b.u32()) >> 1); }
inline PPCVec ppc_vavgsb(PPCVec a, PPCVec b) {
    const PPCLanesU8 move = PPCLanesU8{} + uint8_t(0x80);
    return ppc_vavgub(a.u8() ^ move, b.u8() ^ move).u8() ^ move;
}
inline PPCVec ppc_vavgsh(PPCVec a, PPCVec b) {
    const PPCLanesU16 move = PPCLanesU16{} + uint16_t(0x8000);
    return ppc_vavguh(a.u16() ^ move, b.u16() ^ move).u16() ^ move;
}
inline PPCVec ppc_vavgsw(PPCVec a, PPCVec b) { return (a.s32() | b.s32()) - ((a.s32() ^ b.s32()) >> 1); }

// ---- the greater and the lesser
inline PPCVec ppc_vmaxub(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.u8(), b.u8()); }
inline PPCVec ppc_vmaxuh(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.u16(), b.u16()); }
inline PPCVec ppc_vmaxuw(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.u32(), b.u32()); }
inline PPCVec ppc_vmaxsb(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.s8(), b.s8()); }
inline PPCVec ppc_vmaxsh(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.s16(), b.s16()); }
inline PPCVec ppc_vmaxsw(PPCVec a, PPCVec b) { return __builtin_elementwise_max(a.s32(), b.s32()); }
inline PPCVec ppc_vminub(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.u8(), b.u8()); }
inline PPCVec ppc_vminuh(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.u16(), b.u16()); }
inline PPCVec ppc_vminuw(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.u32(), b.u32()); }
inline PPCVec ppc_vminsb(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.s8(), b.s8()); }
inline PPCVec ppc_vminsh(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.s16(), b.s16()); }
inline PPCVec ppc_vminsw(PPCVec a, PPCVec b) { return __builtin_elementwise_min(a.s32(), b.s32()); }

// ---- comparisons: all ones where they hold
inline PPCVec ppc_vcmpequb(PPCVec a, PPCVec b) { return a.u8() == b.u8(); }
inline PPCVec ppc_vcmpequh(PPCVec a, PPCVec b) { return a.u16() == b.u16(); }
inline PPCVec ppc_vcmpequw(PPCVec a, PPCVec b) { return a.u32() == b.u32(); }
inline PPCVec ppc_vcmpgtub(PPCVec a, PPCVec b) { return a.u8() > b.u8(); }
inline PPCVec ppc_vcmpgtuh(PPCVec a, PPCVec b) { return a.u16() > b.u16(); }
inline PPCVec ppc_vcmpgtuw(PPCVec a, PPCVec b) { return a.u32() > b.u32(); }
inline PPCVec ppc_vcmpgtsb(PPCVec a, PPCVec b) { return a.s8() > b.s8(); }
inline PPCVec ppc_vcmpgtsh(PPCVec a, PPCVec b) { return a.s16() > b.s16(); }
inline PPCVec ppc_vcmpgtsw(PPCVec a, PPCVec b) { return a.s32() > b.s32(); }

// ---- shifts and rotations, each element by the low bits of its own count
inline PPCVec ppc_vslb(PPCVec a, PPCVec b) { return a.u8() << (b.u8() & 7); }
inline PPCVec ppc_vslh(PPCVec a, PPCVec b) { return a.u16() << (b.u16() & 15); }
inline PPCVec ppc_vslw(PPCVec a, PPCVec b) { return a.u32() << (b.u32() & 31); }
inline PPCVec ppc_vsrb(PPCVec a, PPCVec b) { return a.u8() >> (b.u8() & 7); }
inline PPCVec ppc_vsrh(PPCVec a, PPCVec b) { return a.u16() >> (b.u16() & 15); }
inline PPCVec ppc_vsrw(PPCVec a, PPCVec b) { return a.u32() >> (b.u32() & 31); }
inline PPCVec ppc_vsrab(PPCVec a, PPCVec b) { return a.s8() >> (b.s8() & 7); }
inline PPCVec ppc_vsrah(PPCVec a, PPCVec b) { return a.s16() >> (b.s16() & 15); }
inline PPCVec ppc_vsraw(PPCVec a, PPCVec b) { return a.s32() >> (b.s32() & 31); }
inline PPCVec ppc_vrlb(PPCVec a, PPCVec b) { return a.u8() << (b.u8() & 7) | a.u8() >> (-b.u8() & 7); }
inline PPCVec ppc_vrlh(PPCVec a, PPCVec b) { return a.u16() << (b.u16() & 15) | a.u16() >> (-b.u16() & 15); }
inline PPCVec ppc_vrlw(PPCVec a, PPCVec b) { return a.u32() << (b.u32() & 31) | a.u32() >> (-b.u32() & 31); }

}  // namespace nue::legacy::ppc
