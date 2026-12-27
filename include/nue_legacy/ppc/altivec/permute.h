// Vector instructions that move elements: merge, splat, permute, shifts of the whole register, pack and unpack. Part of altivec.h.
//
// The lanes run against the guest's order, so what the guest takes first from a stands last here: __builtin_shufflevector(b, a, ...) counts 0 to 15 from the end of
// b, 16 to 31 from the end of a.
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"

namespace nue::legacy::ppc {

// ---- merge: the first (h) or the last (l) elements of a and b in turn
inline PPCVec ppc_vmrghb(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.v, a.v, 8, 24, 9, 25, 10, 26, 11, 27, 12, 28, 13, 29, 14, 30, 15, 31); }
inline PPCVec ppc_vmrglb(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.v, a.v, 0, 16, 1, 17, 2, 18, 3, 19, 4, 20, 5, 21, 6, 22, 7, 23); }
inline PPCVec ppc_vmrghh(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.u16(), a.u16(), 4, 12, 5, 13, 6, 14, 7, 15); }
inline PPCVec ppc_vmrglh(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.u16(), a.u16(), 0, 8, 1, 9, 2, 10, 3, 11); }
inline PPCVec ppc_vmrghw(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.u32(), a.u32(), 2, 6, 3, 7); }
inline PPCVec ppc_vmrglw(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.u32(), a.u32(), 0, 4, 1, 5); }

// ---- one element, or a number, in all. Of the number of an element only the bits count that it can have.
template <int N> inline PPCVec ppc_vspltb(PPCVec b) {
    constexpr int at = 15 - (N & 15);
    return __builtin_shufflevector(b.v, b.v, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at);
}
template <int N> inline PPCVec ppc_vsplth(PPCVec b) {
    constexpr int at = 7 - (N & 7);
    return __builtin_shufflevector(b.u16(), b.u16(), at, at, at, at, at, at, at, at);
}
template <int N> inline PPCVec ppc_vspltw(PPCVec b) {
    constexpr int at = 3 - (N & 3);
    return __builtin_shufflevector(b.u32(), b.u32(), at, at, at, at);
}
template <int N> inline PPCVec ppc_vspltisb() { return PPCLanesS8{} + int8_t(N); }
template <int N> inline PPCVec ppc_vspltish() { return PPCLanesS16{} + int16_t(N); }
template <int N> inline PPCVec ppc_vspltisw() { return PPCLanesS32{} + int32_t(N); }

// ---- any 16 of the 32 bytes of a and b. The lower five bits of each byte of c count from the first byte of a, which is number 31 from the end of b, a.
inline PPCVec ppc_vperm(PPCVec a, PPCVec b, PPCVec c) {
    const PPCLanesU8 from_end = ~c.v & 0x1F;
#if defined(__aarch64__) || defined(_M_ARM64)
    const uint8x16x2_t both = {{(uint8x16_t)b.v, (uint8x16_t)a.v}};
    return vqtbl2q_u8(both, (uint8x16_t)from_end);
#else
    const PPCVec index = from_end, from_a = index.u16() << 3;           // bit 4, which says that it is one of a's, comes to the top of its byte
    return simde_mm_blendv_epi8(simde_mm_shuffle_epi8(b.i(), index.i()), simde_mm_shuffle_epi8(a.i(), index.i()), from_a.i());
#endif
}

// ---- shifts of the 128 bits, which are one number here as they are there
template <int N> inline PPCVec ppc_vsldoi(PPCVec a, PPCVec b) {         // the 16 bytes of a, b that begin with number N
    static_assert(N >= 0 && N < 16);
    return __builtin_shufflevector(b.v, a.v, 16 - N, 17 - N, 18 - N, 19 - N, 20 - N, 21 - N, 22 - N, 23 - N, 24 - N, 25 - N, 26 - N, 27 - N, 28 - N, 29 - N, 30 - N, 31 - N);
}
// By up to 7 bits. The count is in the last byte of b; the architecture wants it in all the others too and leaves open what happens when it is not.
inline PPCVec ppc_vsl(PPCVec a, PPCVec b) {
    const uint64_t n = b.v[0] & 7u;
    const PPCLanesU64 below = __builtin_shufflevector(a.u64(), PPCLanesU64{}, 2, 0);
    return a.u64() << n | below >> 1 >> (63 - n);
}
inline PPCVec ppc_vsr(PPCVec a, PPCVec b) {
    const uint64_t n = b.v[0] & 7u;
    const PPCLanesU64 above = __builtin_shufflevector(a.u64(), PPCLanesU64{}, 1, 2);
    return a.u64() >> n | above << 1 << (63 - n);
}
// By whole bytes, as many as bits 1 to 4 of the last byte of b say: a window onto numbers of lanes, with nothing on either side.
alignas(64) inline constexpr uint8_t kPpcVWindow[48] = {
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0,    1,    2,    3,    4,    5,    6,    7,
    8,    9,    10,   11,   12,   13,   14,   15,   0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
inline PPCVec ppc_vtable(const uint8_t* at) { return simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(at)); }
inline PPCVec ppc_vslo(PPCVec a, PPCVec b) { return simde_mm_shuffle_epi8(a.i(), ppc_vtable(kPpcVWindow + 16 - (b.v[0] >> 3 & 15)).i()); }
inline PPCVec ppc_vsro(PPCVec a, PPCVec b) { return simde_mm_shuffle_epi8(a.i(), ppc_vtable(kPpcVWindow + 16 + (b.v[0] >> 3 & 15)).i()); }

// ---- pack: each element of a, then of b, into half its size
inline PPCVec ppc_vpkuhum(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.v, a.v, 0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30); }
inline PPCVec ppc_vpkuwum(PPCVec a, PPCVec b) { return __builtin_shufflevector(b.u16(), a.u16(), 0, 2, 4, 6, 8, 10, 12, 14); }
// What does not fit becomes the nearest number that does. It does not fit an unsigned one when an upper half is not 0; a signed one, when that is so after moving it up.
template <class S> inline PPCVec ppc_vpkuhus(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesU16 most = PPCLanesU16{} + uint16_t(0xFF);
    ppc_vsat(sat, PPCVec((a.u16() | b.u16()) >> 8));
    return ppc_vpkuhum(__builtin_elementwise_min(a.u16(), most), __builtin_elementwise_min(b.u16(), most));
}
template <class S> inline PPCVec ppc_vpkuwus(S& sat, PPCVec a, PPCVec b) {
    const PPCLanesU32 most = PPCLanesU32{} + 0xFFFFu;
    ppc_vsat(sat, PPCVec((a.u32() | b.u32()) >> 16));
    return ppc_vpkuwum(__builtin_elementwise_min(a.u32(), most), __builtin_elementwise_min(b.u32(), most));
}
template <class S> inline PPCVec ppc_vpkshus(S& sat, PPCVec a, PPCVec b) {
    ppc_vsat(sat, PPCVec((a.u16() | b.u16()) >> 8));
    return simde_mm_packus_epi16(b.i(), a.i());
}
template <class S> inline PPCVec ppc_vpkswus(S& sat, PPCVec a, PPCVec b) {
    ppc_vsat(sat, PPCVec((a.u32() | b.u32()) >> 16));
    return simde_mm_packus_epi32(b.i(), a.i());
}
template <class S> inline PPCVec ppc_vpkshss(S& sat, PPCVec a, PPCVec b) {
    ppc_vsat(sat, PPCVec(((a.u16() + 0x80) | (b.u16() + 0x80)) >> 8));
    return simde_mm_packs_epi16(b.i(), a.i());
}
template <class S> inline PPCVec ppc_vpkswss(S& sat, PPCVec a, PPCVec b) {
    ppc_vsat(sat, PPCVec(((a.u32() + 0x8000u) | (b.u32() + 0x8000u)) >> 16));
    return simde_mm_packs_epi32(b.i(), a.i());
}
// ---- pixels: 1, 5, 5 and 5 bits, cut from the lowest bit of the first byte of a word and the highest bits of the other three
inline PPCLanesU32 ppc_vpixels(PPCVec a) { return (a.u32() >> 9 & 0xFC00) | (a.u32() >> 6 & 0x03E0) | (a.u32() >> 3 & 0x001F); }
inline PPCVec ppc_vpkpx(PPCVec a, PPCVec b) { return ppc_vpkuwum(ppc_vpixels(a), ppc_vpixels(b)); }

// ---- unpack: the first (h) or the last (l) half of b, each element with its sign in twice the size
inline PPCVec ppc_vupkhsb(PPCVec b) { return __builtin_convertvector(__builtin_shufflevector(b.s8(), b.s8(), 8, 9, 10, 11, 12, 13, 14, 15), PPCLanesS16); }
inline PPCVec ppc_vupklsb(PPCVec b) { return __builtin_convertvector(__builtin_shufflevector(b.s8(), b.s8(), 0, 1, 2, 3, 4, 5, 6, 7), PPCLanesS16); }
inline PPCVec ppc_vupkhsh(PPCVec b) { return __builtin_convertvector(__builtin_shufflevector(b.s16(), b.s16(), 4, 5, 6, 7), PPCLanesS32); }
inline PPCVec ppc_vupklsh(PPCVec b) { return __builtin_convertvector(__builtin_shufflevector(b.s16(), b.s16(), 0, 1, 2, 3), PPCLanesS32); }
// A pixel's first bit fills a byte, the three numbers of five bits get one each.
inline PPCVec ppc_vwide_pixels(PPCVec wide) {
    const PPCLanesU32 p = wide.u32();
    return (p & 0xFF000000u) | (p << 6 & 0x001F0000u) | (p << 3 & 0x00001F00u) | (p & 0x0000001Fu);
}
inline PPCVec ppc_vupkhpx(PPCVec b) { return ppc_vwide_pixels(ppc_vupkhsh(b)); }
inline PPCVec ppc_vupklpx(PPCVec b) { return ppc_vwide_pixels(ppc_vupklsh(b)); }

}  // namespace nue::legacy::ppc
