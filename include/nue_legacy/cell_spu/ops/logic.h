// Instructions on bits, and masks: from bits to elements and back. Part of ops.h.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

// ---- logic
inline SPURegister spu_and(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u64(ra) & spu_u64(rb)); }
inline SPURegister spu_andc(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u64(ra) & ~spu_u64(rb)); }
inline SPURegister spu_or(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u64(ra) | spu_u64(rb)); }
inline SPURegister spu_orc(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u64(ra) | ~spu_u64(rb)); }
inline SPURegister spu_xor(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u64(ra) ^ spu_u64(rb)); }
inline SPURegister spu_nand(const SPURegister& ra, const SPURegister& rb) { return spu_from(~(spu_u64(ra) & spu_u64(rb))); }
inline SPURegister spu_nor(const SPURegister& ra, const SPURegister& rb) { return spu_from(~(spu_u64(ra) | spu_u64(rb))); }
inline SPURegister spu_eqv(const SPURegister& ra, const SPURegister& rb) { return spu_from(~(spu_u64(ra) ^ spu_u64(rb))); }
inline SPURegister spu_selb(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {      // a bit of rb where rc has a one
    return spu_from((spu_u64(ra) & ~spu_u64(rc)) | (spu_u64(rb) & spu_u64(rc)));
}

// With a number: its lower 8 bits for bytes, the number with its sign for halfwords and words.
inline SPURegister spu_andbi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u8(ra) & spu_all8(uint8_t(i10))); }
inline SPURegister spu_andhi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u16(ra) & spu_all16(uint16_t(i10))); }
inline SPURegister spu_andi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u32(ra) & spu_all32(uint32_t(i10))); }
inline SPURegister spu_orbi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u8(ra) | spu_all8(uint8_t(i10))); }
inline SPURegister spu_orhi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u16(ra) | spu_all16(uint16_t(i10))); }
inline SPURegister spu_ori(const SPURegister& ra, int32_t i10) { return spu_from(spu_u32(ra) | spu_all32(uint32_t(i10))); }
inline SPURegister spu_xorbi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u8(ra) ^ spu_all8(uint8_t(i10))); }
inline SPURegister spu_xorhi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u16(ra) ^ spu_all16(uint16_t(i10))); }
inline SPURegister spu_xori(const SPURegister& ra, int32_t i10) { return spu_from(spu_u32(ra) ^ spu_all32(uint32_t(i10))); }

inline SPURegister spu_orx(const SPURegister& ra) {                     // all words into the first; the others become 0
    const SPULanesU64 a = spu_u64(ra);
    const uint64_t both = a[0] | a[1];
    SPURegister r;
    spu_preferred(r, uint32_t(both | both >> 32));
    return r;
}

// ---- a mask for each element from the lowest bits of the first word. The highest of them is for the guest's first element: bit n and lane n belong together.
inline SPURegister spu_fsm(const SPURegister& ra) { return spu_from((spu_all32(ra.u32[3]) & SPULanesU32{1, 2, 4, 8}) != 0); }
inline SPURegister spu_fsmh(const SPURegister& ra) { return spu_from((spu_all16(uint16_t(ra.u32[3])) & SPULanesU16{1, 2, 4, 8, 16, 32, 64, 128}) != 0); }
inline SPURegister spu_fsmb(const SPURegister& ra) {
    const SPULanesU8 a = spu_u8(ra), bits = {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128};
    return spu_from((__builtin_shufflevector(a, a, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 13) & bits) != 0);
}
// ---- and back: the lowest bit of each element, gathered in the first word
inline SPURegister spu_gb(const SPURegister& ra) {
    SPURegister r;
    spu_preferred(r, uint32_t(simde_mm_movemask_ps((simde__m128)(spu_u32(ra) << 31))));
    return r;
}
inline SPURegister spu_gbh(const SPURegister& ra) {
    SPURegister r;                                                      // packed to bytes, the sign of a halfword is that of its byte
    spu_preferred(r, uint32_t(simde_mm_movemask_epi8(simde_mm_packs_epi16((simde__m128i)(spu_u16(ra) << 15), simde_mm_setzero_si128()))));
    return r;
}
inline SPURegister spu_gbb(const SPURegister& ra) {
    SPURegister r;
    spu_preferred(r, uint32_t(simde_mm_movemask_epi8((simde__m128i)(spu_u16(ra) << 7))));
    return r;
}

}  // namespace nue::legacy::cell_spu
