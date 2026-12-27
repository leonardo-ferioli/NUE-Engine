// Instructions that compute with whole numbers, each element by itself. Part of ops.h. Sums that go round are made on unsigned lanes.
//
// Numbers in an instruction are arguments with their sign, as isa::decode() gives them. "Subtract from": the first operand is taken away from the second.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

// ---- add and subtract
inline SPURegister spu_ah(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u16(ra) + spu_u16(rb)); }
inline SPURegister spu_ahi(const SPURegister& ra, int32_t i10) { return spu_from(spu_u16(ra) + spu_all16(uint16_t(i10))); }
inline SPURegister spu_a(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u32(ra) + spu_u32(rb)); }
inline SPURegister spu_ai(const SPURegister& ra, int32_t i10) { return spu_from(spu_u32(ra) + spu_all32(uint32_t(i10))); }
inline SPURegister spu_sfh(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u16(rb) - spu_u16(ra)); }
inline SPURegister spu_sfhi(const SPURegister& ra, int32_t i10) { return spu_from(spu_all16(uint16_t(i10)) - spu_u16(ra)); }
inline SPURegister spu_sf(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u32(rb) - spu_u32(ra)); }
inline SPURegister spu_sfi(const SPURegister& ra, int32_t i10) { return spu_from(spu_all32(uint32_t(i10)) - spu_u32(ra)); }

// ---- wider numbers, word by word. The carry is the lowest bit of a word: of rt when it goes in. A subtraction adds the complement, so its carry says that nothing was borrowed.
inline SPURegister spu_addx(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) { return spu_from(spu_u32(ra) + spu_u32(rb) + (spu_u32(rt) & 1)); }
inline SPURegister spu_sfx(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) { return spu_from(spu_u32(rb) + ~spu_u32(ra) + (spu_u32(rt) & 1)); }
inline SPURegister spu_cg(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU32 a = spu_u32(ra), sum = a + spu_u32(rb);
    return spu_from((SPULanesU32)(sum < a) >> 31);
}
inline SPURegister spu_cgx(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) {
    const SPULanesU32 a = spu_u32(ra), sum = a + spu_u32(rb), all = sum + (spu_u32(rt) & 1);
    return spu_from(((SPULanesU32)(sum < a) | (SPULanesU32)(all < sum)) >> 31);
}
inline SPURegister spu_bg(const SPURegister& ra, const SPURegister& rb) { return spu_from((SPULanesU32)(spu_u32(rb) >= spu_u32(ra)) >> 31); }
inline SPURegister spu_bgx(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) {
    const SPULanesU32 a = spu_u32(ra), b = spu_u32(rb);
    return spu_from(((SPULanesU32)(b > a) >> 31) | ((SPULanesU32)(b == a) & spu_u32(rt) & 1));
}

// ---- multiply: halves of words, and words as results
inline SPULanesS32 spu_low_half(const SPURegister& r) { return (SPULanesS32)(spu_u32(r) << 16) >> 16; }
inline SPULanesS32 spu_high_half(const SPURegister& r) { return spu_s32(r) >> 16; }
inline SPURegister spu_mpy(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_low_half(ra) * spu_low_half(rb)); }
inline SPURegister spu_mpyi(const SPURegister& ra, int32_t i10) { return spu_from(spu_low_half(ra) * (SPULanesS32)spu_all32(uint32_t(i10))); }
inline SPURegister spu_mpyu(const SPURegister& ra, const SPURegister& rb) { return spu_from((spu_u32(ra) & 0xFFFF) * (spu_u32(rb) & 0xFFFF)); }
inline SPURegister spu_mpyui(const SPURegister& ra, int32_t i10) { return spu_from((spu_u32(ra) & 0xFFFF) * spu_all32(uint32_t(i10) & 0xFFFF)); }     // the sign is spread first
inline SPURegister spu_mpya(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    return spu_from((SPULanesU32)(spu_low_half(ra) * spu_low_half(rb)) + spu_u32(rc));
}
inline SPURegister spu_mpyh(const SPURegister& ra, const SPURegister& rb) { return spu_from(((spu_u32(ra) >> 16) * (spu_u32(rb) & 0xFFFF)) << 16); }
inline SPURegister spu_mpys(const SPURegister& ra, const SPURegister& rb) { return spu_from((spu_low_half(ra) * spu_low_half(rb)) >> 16); }
inline SPURegister spu_mpyhh(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_high_half(ra) * spu_high_half(rb)); }
inline SPURegister spu_mpyhha(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) {
    return spu_from((SPULanesU32)(spu_high_half(ra) * spu_high_half(rb)) + spu_u32(rt));
}
inline SPURegister spu_mpyhhu(const SPURegister& ra, const SPURegister& rb) { return spu_from((spu_u32(ra) >> 16) * (spu_u32(rb) >> 16)); }
inline SPURegister spu_mpyhhau(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt) {
    return spu_from((spu_u32(ra) >> 16) * (spu_u32(rb) >> 16) + spu_u32(rt));
}

// ---- count
inline SPURegister spu_clz(const SPURegister& ra) {
    const SPULanesU32 a = spu_u32(ra);
    const auto zeros = [](uint32_t n) { return n ? uint32_t(__builtin_clz(n)) : 32u; };
    return spu_from(SPULanesU32{zeros(a[0]), zeros(a[1]), zeros(a[2]), zeros(a[3])});
}
inline SPURegister spu_cntb(const SPURegister& ra) {                    // the ones of each byte: of its two halves, from a table
    const SPURegister ones = spu_from(SPULanesU8{0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4});
    const SPULanesU8 a = spu_u8(ra);
    return spu_from(spu_u8(spu_table(ones, a & 15)) + spu_u8(spu_table(ones, a >> 4)));
}

// ---- bytes
inline SPURegister spu_avgb(const SPURegister& ra, const SPURegister& rb) { return spu_from(simde_mm_avg_epu8(ra.v, rb.v)); }
inline SPURegister spu_absdb(const SPURegister& ra, const SPURegister& rb) {
    return spu_from((SPULanesU8)simde_mm_max_epu8(ra.v, rb.v) - (SPULanesU8)simde_mm_min_epu8(ra.v, rb.v));
}
// The sum of the four bytes of each word: of rb in the upper half of the result, of ra in the lower one.
inline SPURegister spu_sumb(const SPURegister& ra, const SPURegister& rb) {
    const auto sum = [](const SPURegister& r) {
        const SPULanesU32 v = spu_u32(r), pairs = (v & 0x00FF00FF) + (v >> 8 & 0x00FF00FF);
        return (pairs + (pairs >> 16)) & 0xFFFF;
    };
    return spu_from(sum(rb) << 16 | sum(ra));
}

// ---- spread the sign of the lower half of each element
inline SPURegister spu_xsbh(const SPURegister& ra) { return spu_from((SPULanesS16)(spu_u16(ra) << 8) >> 8); }
inline SPURegister spu_xshw(const SPURegister& ra) { return spu_from(spu_low_half(ra)); }
inline SPURegister spu_xswd(const SPURegister& ra) { return spu_from((SPULanesS64)(spu_u64(ra) << 32) >> 32); }

}  // namespace nue::legacy::cell_spu
