// Any bytes of two registers, and the control words that put a scalar into a quadword. Part of ops.h.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

// Each byte of rc says what its place gets: 0x00 to 0x7F the byte with the number in its lower five bits, counted from the first of ra; 10xxxxxx nothing; 110xxxxx 0xFF;
// 111xxxxx 0x80. The guest counts from the first byte, which is the last lane, hence the exclusive or.
inline SPURegister spu_shufb(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    const SPULanesU8 c = spu_u8(rc), at = c ^ 0x0F;
    const SPURegister constants = spu_from(SPULanesU8{0, 0, 0, 0, 0, 0, 0xFF, 0x80, 0, 0, 0, 0, 0, 0, 0, 0});
    const SPULanesU8 constant = spu_u8(spu_table(constants, c >> 5));
#if defined(__aarch64__) || defined(_M_ARM64)
    const uint8x16x2_t both = {{(uint8x16_t)ra.v, (uint8x16_t)rb.v}};
    return spu_from((SPULanesU8)vqtbl2q_u8(both, (uint8x16_t)(at & 0x9F)) | constant);
#else
    const SPULanesU16 from_b = (SPULanesU16)c << 3;                     // bit 4, which says that it is one of rb's, comes to the top of its byte
    return spu_from((SPULanesU8)simde_mm_blendv_epi8(spu_table(ra, at).v, spu_table(rb, at).v, (simde__m128i)from_b) | constant);
#endif
}

// A control word for shufb that takes everything from the second register except one element, which comes from where the first one has its scalar. Only the place of the element in
// its quadword counts, and its own size is cut from it.
inline constexpr SPULanesU8 kSpuKeep = {0x1F, 0x1E, 0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10};
inline SPURegister spu_cbd(uint32_t address) {
    const SPULanesU8 here = (SPULanesU8)(kSpuCount == spu_all8(uint8_t(~address & 15)));
    return spu_from((kSpuKeep & ~here) | (here & 0x03));
}
inline SPURegister spu_chd(uint32_t address) {
    const SPULanesU16 here = (SPULanesU16)(SPULanesU16{0, 1, 2, 3, 4, 5, 6, 7} == spu_all16(uint16_t(~address >> 1 & 7)));
    return spu_from(((SPULanesU16)kSpuKeep & ~here) | (here & 0x0203));
}
inline SPURegister spu_cwd(uint32_t address) {
    const SPULanesU32 here = (SPULanesU32)(SPULanesU32{0, 1, 2, 3} == spu_all32(~address >> 2 & 3));
    return spu_from(spu_choose(here, spu_all32(0x00010203), (SPULanesU32)kSpuKeep));
}
inline SPURegister spu_cdd(uint32_t address) {
    const uint64_t scalar = 0x0001020304050607ull, first = 0x1011121314151617ull, second = 0x18191A1B1C1D1E1Full;
    return spu_from(address & 8 ? SPULanesU64{scalar, first} : SPULanesU64{second, scalar});
}
// The instructions: a register and a number, or two registers.
inline SPURegister spu_cbd(const SPURegister& ra, int32_t i7) { return spu_cbd(ra.u32[3] + uint32_t(i7)); }
inline SPURegister spu_chd(const SPURegister& ra, int32_t i7) { return spu_chd(ra.u32[3] + uint32_t(i7)); }
inline SPURegister spu_cwd(const SPURegister& ra, int32_t i7) { return spu_cwd(ra.u32[3] + uint32_t(i7)); }
inline SPURegister spu_cdd(const SPURegister& ra, int32_t i7) { return spu_cdd(ra.u32[3] + uint32_t(i7)); }
inline SPURegister spu_cbx(const SPURegister& ra, const SPURegister& rb) { return spu_cbd(ra.u32[3] + rb.u32[3]); }
inline SPURegister spu_chx(const SPURegister& ra, const SPURegister& rb) { return spu_chd(ra.u32[3] + rb.u32[3]); }
inline SPURegister spu_cwx(const SPURegister& ra, const SPURegister& rb) { return spu_cwd(ra.u32[3] + rb.u32[3]); }
inline SPURegister spu_cdx(const SPURegister& ra, const SPURegister& rb) { return spu_cdd(ra.u32[3] + rb.u32[3]); }

}  // namespace nue::legacy::cell_spu
