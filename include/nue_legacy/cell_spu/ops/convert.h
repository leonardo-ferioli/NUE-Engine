// Conversions between integers and singles by the host's vector unit. Part of ops.h; namespace `fast`. They need the state of host_mode.h, and give what the exact ones do.
//
// i8 is the field of the instruction. For the scales that an assembler takes, 0 to 127, a power of two is only a change of the exponent; for others the exact form is called.
#pragma once
#include "nue_legacy/cell_spu/ops/float.h"

namespace nue::legacy::cell_spu::fast {

// The host cuts the integer to 24 bits. `down` is then taken from its exponent; what has no exponent left becomes 0, and an integer 0 stays one.
inline SPURegister spu_scaled_down(SPULanesU32 single, uint32_t down) {
    const SPULanesS32 left = (SPULanesS32)(single & kSpuLargest) > (SPULanesS32)spu_all32(down << 23 | 0x007FFFFFu);
    return spu_from((single - spu_all32(down << 23)) & (SPULanesU32)left);
}
inline SPURegister spu_csflt(const SPURegister& ra, int32_t i8) {
    const uint32_t down = 155u - (uint32_t(i8) & 0xFF);
    if (down > 127) return exact::spu_csflt(ra, i8);
    return spu_scaled_down((SPULanesU32)simde_mm_cvtepi32_ps((simde__m128i)spu_hidden(spu_s32(ra))), down);
}
inline SPURegister spu_cuflt(const SPURegister& ra, int32_t i8) {
    const uint32_t down = 155u - (uint32_t(i8) & 0xFF);
    if (down > 127) return exact::spu_cuflt(ra, i8);
    // The host converts integers with a sign. One from 2^31 on loses its last bit, which would be cut off anyway, and gets it back in the exponent.
    const SPULanesU32 a = spu_hidden(spu_u32(ra)), large = (SPULanesU32)((SPULanesS32)a >> 31);
    const SPULanesU32 single = (SPULanesU32)simde_mm_cvtepi32_ps((simde__m128i)spu_choose(large, a >> 1, a));
    return spu_scaled_down(single + (large & 0x00800000u), down);
}

// `up` is added to the exponent by a multiplication, which is without loss or ends above every integer. Which numbers do not fit is seen from their bits, so an exponent of 255
// counts as what it is.
inline SPURegister spu_cflts(const SPURegister& ra, int32_t i8) {
    const uint32_t up = 173u - (uint32_t(i8) & 0xFF);
    if (up > 127) return exact::spu_cflts(ra, i8);
    const SPULanesF32 a = spu_hidden(spu_f32(ra)), scaled = a * (SPULanesF32)spu_all32((127 + up) << 23);
    const SPULanesU32 over = (SPULanesU32)((SPULanesS32)((SPULanesU32)a & kSpuLargest) >= (SPULanesS32)spu_all32((158 - up) << 23));             // 2^31 and more
    const SPULanesU32 most = (SPULanesU32)((SPULanesS32)a >> 31) ^ kSpuLargest;
    return spu_from(spu_choose(over, most, (SPULanesU32)simde_mm_cvttps_epi32((simde__m128)scaled)));
}
inline SPURegister spu_cfltu(const SPURegister& ra, int32_t i8) {
    const uint32_t up = 173u - (uint32_t(i8) & 0xFF);
    if (up > 127) return exact::spu_cfltu(ra, i8);
    const SPULanesF32 a = spu_hidden(spu_f32(ra)), scaled = a * (SPULanesF32)spu_all32((127 + up) << 23);
    const SPULanesU32 large = (SPULanesU32)((SPULanesS32)a >= (SPULanesS32)spu_all32((158 - up) << 23));                                           // 2^31 and more: that much is
    const SPULanesU32 over = (SPULanesU32)((SPULanesS32)a >= (SPULanesS32)spu_all32((159 - up) << 23));                                            // converted by itself
    const SPULanesF32 rest = scaled - (SPULanesF32)(large & 0x4F000000u);
    const SPULanesU32 whole = (SPULanesU32)simde_mm_cvttps_epi32((simde__m128)rest) ^ (large & kSpuSign);
    return spu_from((whole | over) & ~(SPULanesU32)((SPULanesS32)a >> 31));
}

}  // namespace nue::legacy::cell_spu::fast
