// Shifts and rotations. Part of ops.h.
//
// The count is taken from the matching element of rb, from the first word of rb for the whole quadword, or from the instruction. Counts are cut to one bit more than an element
// needs, so a shift can push everything out. The "rotate and mask" kinds (rotm, rotma and their like) shift right, by the count with its sign turned: rotmi with -5 shifts by 5.
//
// A quadword is one number of 128 bits here as on the console, so left and right mean the same on both.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

// ---- words and halfwords
inline SPURegister spu_shl(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU32 n = spu_u32(rb) & 63;
    return spu_from((spu_u32(ra) << (n & 31)) & (SPULanesU32)(n < 32));
}
inline SPURegister spu_shlh(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU16 n = spu_u16(rb) & 31;
    return spu_from((spu_u16(ra) << (n & 15)) & (SPULanesU16)(n < 16));
}
inline SPURegister spu_rot(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU32 a = spu_u32(ra), n = spu_u32(rb);
    return spu_from(a << (n & 31) | a >> (-n & 31));
}
inline SPURegister spu_roth(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU16 a = spu_u16(ra), n = spu_u16(rb);
    return spu_from(a << (n & 15) | a >> (-n & 15));
}
inline SPURegister spu_rotm(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU32 n = -spu_u32(rb) & 63;
    return spu_from((spu_u32(ra) >> (n & 31)) & (SPULanesU32)(n < 32));
}
inline SPURegister spu_rothm(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU16 n = -spu_u16(rb) & 31;
    return spu_from((spu_u16(ra) >> (n & 15)) & (SPULanesU16)(n < 16));
}
inline SPURegister spu_rotma(const SPURegister& ra, const SPURegister& rb) {        // the sign comes in; with 32 and more nothing else is left
    const SPULanesU32 n = -spu_u32(rb) & 63, most = (n | (SPULanesU32)(n > 31)) & 31;
    return spu_from(spu_s32(ra) >> (SPULanesS32)most);
}
inline SPURegister spu_rotmah(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU16 n = -spu_u16(rb) & 31, most = (n | (SPULanesU16)(n > 15)) & 15;
    return spu_from(spu_s16(ra) >> (SPULanesS16)most);
}
inline SPURegister spu_shli(const SPURegister& ra, int32_t i7) { return spu_shl(ra, spu_from(spu_all32(uint32_t(i7)))); }
inline SPURegister spu_shlhi(const SPURegister& ra, int32_t i7) { return spu_shlh(ra, spu_from(spu_all16(uint16_t(i7)))); }
inline SPURegister spu_roti(const SPURegister& ra, int32_t i7) { return spu_rot(ra, spu_from(spu_all32(uint32_t(i7)))); }
inline SPURegister spu_rothi(const SPURegister& ra, int32_t i7) { return spu_roth(ra, spu_from(spu_all16(uint16_t(i7)))); }
inline SPURegister spu_rotmi(const SPURegister& ra, int32_t i7) { return spu_rotm(ra, spu_from(spu_all32(uint32_t(i7)))); }
inline SPURegister spu_rothmi(const SPURegister& ra, int32_t i7) { return spu_rothm(ra, spu_from(spu_all16(uint16_t(i7)))); }
inline SPURegister spu_rotmai(const SPURegister& ra, int32_t i7) { return spu_rotma(ra, spu_from(spu_all32(uint32_t(i7)))); }
inline SPURegister spu_rotmahi(const SPURegister& ra, int32_t i7) { return spu_rotmah(ra, spu_from(spu_all16(uint16_t(i7)))); }

// ---- the quadword by up to 7 bits: what leaves one half comes into the other
inline SPURegister spu_shlqbii(const SPURegister& ra, int32_t i7) {
    const uint64_t n = uint32_t(i7) & 7;
    const SPULanesU64 a = spu_u64(ra), below = __builtin_shufflevector(a, SPULanesU64{}, 2, 0);
    return spu_from(a << n | below >> 1 >> (63 - n));
}
inline SPURegister spu_rotqbii(const SPURegister& ra, int32_t i7) {
    const uint64_t n = uint32_t(i7) & 7;
    const SPULanesU64 a = spu_u64(ra), other = __builtin_shufflevector(a, a, 1, 0);
    return spu_from(a << n | other >> 1 >> (63 - n));
}
inline SPURegister spu_rotqmbii(const SPURegister& ra, int32_t i7) {
    const uint64_t n = -uint32_t(i7) & 7;
    const SPULanesU64 a = spu_u64(ra), above = __builtin_shufflevector(a, SPULanesU64{}, 1, 2);
    return spu_from(a >> n | above << 1 << (63 - n));
}
inline SPURegister spu_shlqbi(const SPURegister& ra, const SPURegister& rb) { return spu_shlqbii(ra, int32_t(rb.u32[3] & 7)); }
inline SPURegister spu_rotqbi(const SPURegister& ra, const SPURegister& rb) { return spu_rotqbii(ra, int32_t(rb.u32[3] & 7)); }
inline SPURegister spu_rotqmbi(const SPURegister& ra, const SPURegister& rb) { return spu_rotqmbii(ra, int32_t(rb.u32[3] & 7)); }

// ---- the quadword by whole bytes. A lane takes the byte `n` lanes below it or above it; past either end the number of the lane has its top bit set, which gives 0.
inline SPURegister spu_shlqbyi(const SPURegister& ra, int32_t i7) { return spu_table(ra, kSpuCount - spu_all8(uint8_t(i7 & 31))); }
inline SPURegister spu_rotqbyi(const SPURegister& ra, int32_t i7) { return spu_table(ra, (kSpuCount - spu_all8(uint8_t(i7 & 15))) & 15); }
inline SPURegister spu_rotqmbyi(const SPURegister& ra, int32_t i7) { return spu_table(ra, kSpuCount + spu_all8(uint8_t((-uint32_t(i7) & 31) + 0x70))); }
inline SPURegister spu_shlqby(const SPURegister& ra, const SPURegister& rb) { return spu_shlqbyi(ra, int32_t(rb.u32[3] & 31)); }
inline SPURegister spu_rotqby(const SPURegister& ra, const SPURegister& rb) { return spu_rotqbyi(ra, int32_t(rb.u32[3] & 15)); }
inline SPURegister spu_rotqmby(const SPURegister& ra, const SPURegister& rb) { return spu_rotqmbyi(ra, int32_t(rb.u32[3] & 31)); }
// With the count in bits, of which the lower three are left to the instructions above.
inline SPURegister spu_shlqbybi(const SPURegister& ra, const SPURegister& rb) { return spu_shlqbyi(ra, int32_t(rb.u32[3] >> 3 & 31)); }
inline SPURegister spu_rotqbybi(const SPURegister& ra, const SPURegister& rb) { return spu_rotqbyi(ra, int32_t(rb.u32[3] >> 3 & 15)); }
inline SPURegister spu_rotqmbybi(const SPURegister& ra, const SPURegister& rb) { return spu_rotqmbyi(ra, int32_t(rb.u32[3] >> 3 & 31)); }

}  // namespace nue::legacy::cell_spu
