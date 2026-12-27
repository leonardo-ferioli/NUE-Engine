// The estimates of 1 / x and 1 / sqrt(x), and the interpolation that makes 12 good bits of them. Part of ops.h. Integers only: right in any state of the host.
//
// An estimate is no number that is near the result. It is a point and a slope: 13 bits of a fraction, 10 bits of a step, taken from a table by the upper bits of x. `fi` takes the
// step as many times off as the lower bits of x say. Every division of a program begins with this pair, so the last bits of its results depend on the table.
//
// The two tables are numbers of the hardware, taken from ps3recomp (https://github.com/sp00nznet/ps3recomp at e85647a, runtime/spu/spu_helpers.h), MIT, Copyright (c) 2026
// Ned Heller / sp00nznet: src/legacy/cell_spu/third_party/ps3recomp/LICENSE. That `fi` fits 32 bits when the first bit is kept apart is after its form for AVX2.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

inline constexpr uint32_t kSpuReciprocal[32] = {                        // by bits 22 to 18 of x
    0x7FFBE0, 0x7F87A6, 0x70EF72, 0x708B40, 0x638B12, 0x633AEA, 0x5792C4, 0x574AA0, 0x4CCA7E, 0x4C9262, 0x430A44, 0x42D62A, 0x3A2E12, 0x39FDFA, 0x3215E4, 0x31F1D2,
    0x2AA9BE, 0x2A85AC, 0x23D59A, 0x23BD8E, 0x1D8576, 0x1D8576, 0x17AD5A, 0x17AD5A, 0x124543, 0x124543, 0x0D392D, 0x0D392D, 0x08851A, 0x08851A, 0x041D07, 0x041D07,
};
inline constexpr uint32_t kSpuReciprocalRoot[64] = {                    // by bits 23 to 18: the first half for even exponents
    0x350160, 0x34E954, 0x2F993D, 0x2F993D, 0x2AA523, 0x2AA523, 0x26190D, 0x26190D, 0x21E4F9, 0x21E4F9, 0x1E00E9, 0x1E00E9, 0x1A5CD9, 0x1A5CD9, 0x16F8CB, 0x16F8CB,
    0x13CCC0, 0x13CCC0, 0x10CCB3, 0x10CCB3, 0x0E00AA, 0x0E00AA, 0x0B58A1, 0x0B58A1, 0x08D498, 0x08D498, 0x067491, 0x067491, 0x043089, 0x043089, 0x020C83, 0x020C83,
    0x7FFDF4, 0x7FD1DE, 0x7859C8, 0x783DBA, 0x71559C, 0x71559C, 0x6AE57C, 0x6AE57C, 0x64F561, 0x64F561, 0x5F7149, 0x5F7149, 0x5A4D33, 0x5A4D33, 0x55811F, 0x55811F,
    0x51050F, 0x51050F, 0x4CC8FE, 0x4CC8FE, 0x48D0F0, 0x48D0F0, 0x4510E4, 0x4510E4, 0x4180D7, 0x4180D7, 0x3E24CC, 0x3E24CC, 0x3AF4C3, 0x3AF4C3, 0x37E8BA, 0x37E8BA,
};

inline SPURegister spu_frest(const SPURegister& ra) {
    const SPULanesU32 a = spu_u32(ra), at = a >> 18 & 31, exponent = a >> 23 & 0xFF;
    const SPULanesU32 points = {kSpuReciprocal[at[0]], kSpuReciprocal[at[1]], kSpuReciprocal[at[2]], kSpuReciprocal[at[3]]};
    const SPULanesU32 turned = (253 - exponent) & (SPULanesU32)(exponent < 253);                                 // too small for a number: 0
    return spu_from((a & 0x80000000u) | spu_choose((SPULanesU32)(exponent == 0), spu_all32(255), turned) << 23 | points);                  // 1 / 0 is as large as can be
}
inline SPURegister spu_frsqest(const SPURegister& ra) {                 // of the number without its sign
    const SPULanesU32 a = spu_u32(ra), at = a >> 18 & 63, exponent = a >> 23 & 0xFF;
    const SPULanesU32 points = {kSpuReciprocalRoot[at[0]], kSpuReciprocalRoot[at[1]], kSpuReciprocalRoot[at[2]], kSpuReciprocalRoot[at[3]]};
    return spu_from(spu_choose((SPULanesU32)(exponent == 0), spu_all32(255), 190 - ((exponent + 1) >> 1)) << 23 | points);
}

// rb is an estimate, ra the x it was made of. (1.point - 0.000step * 0.x) * 2^exponent, cut off: with the point at 2^32 all of it is whole, the difference lies between 7/8 and 2,
// and its lower 32 bits are enough when one knows whether it is below 1.
inline SPURegister spu_fi(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesU32 estimate = spu_u32(rb), exponent = estimate >> 23 & 0xFF;
    const SPULanesU32 point = (estimate >> 10 & 0x1FFF) << 19, steps = (estimate & 0x3FF) * (spu_u32(ra) & 0x7FFFF);
    const SPULanesU32 below = (SPULanesU32)(point < steps), rest = point - steps;                                 // below 1: one bit further, one exponent less
    const SPULanesU32 fraction = spu_choose(below, rest >> 8, rest >> 9) & 0x007FFFFF, scale = exponent - (below & 1);
    const SPULanesU32 number = (SPULanesU32)(exponent != 0) & (SPULanesU32)(scale != 0);                          // an estimate of 0, or a result too small
    return spu_from(((estimate & 0x80000000u) | scale << 23 | fraction) & number);
}

}  // namespace nue::legacy::cell_spu
