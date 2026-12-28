// What single precision leaves in FPSCR. Part of ops.h. Integers only: right in any state of the host.
//
//   r3 = spu_fa(r4, r5);        r3 = spu_fa(r4, r5, ctx.fpscr);             the same result; the second one also writes down what was out of the ordinary
//
// fa fs fm fma fms fnms fi csflt cuflt frest frsqest have this second form (isa::notes() of the table). The flags stay until fscrwr, and only fscrrd can see them: hardly a program
// looks, so recompiled code takes the short form unless its image does. The interpreter always takes the long one.
//
// The rules are those of the Synergistic Processor Unit Instruction Set Architecture 1.2, section 9.1 with table 9-2, and 9.3 for the places. No recording of a console says more. A
// result is looked at before it is cut:
//   overflow     it is larger than the largest number, also when it has the same exponent and only digits behind the last bit;
//   underflow    it is not 0, and smaller than 2^-126;
//   differs      IEEE might say something else: one of these two, an exponent of 255 in an operand or in the result, a denormal operand;
//   division     an estimate of a number with an exponent of 0, which is the number 0. The estimates set nothing else.
#pragma once
#include "nue_legacy/cell_spu/ops/convert.h"
#include "nue_legacy/cell_spu/ops/estimate.h"
#include "nue_legacy/cell_spu/ops/float.h"
#include "nue_legacy/cell_spu/ops/float_exact.h"

namespace nue::legacy::cell_spu {

// Each word of the result has its own, in the word of FPSCR with the same number.
enum SPUSingleFlag : uint32_t { kSpuSingleDiffers = 1, kSpuSingleUnderflow = 2, kSpuSingleOverflow = 4 };
inline constexpr uint32_t kSpuDivideByZero = 0x800;                     // of the guest's word 0, all in the last word of FPSCR; those of words 1, 2, 3 are the bits below it

inline uint32_t spu_cut_flags(const SPUWide& n) {                       // what spu_cut(n) does to n
    if (!n.m) return 0;
    const int top = spu_top(n.m), exponent = top + n.e + 127;
    if (exponent < 1) return kSpuSingleUnderflow | kSpuSingleDiffers;
    if (exponent < 255) return 0;
    const unsigned __int128 largest = 0xFFFFFF;                         // its 24 digits
    const bool over = exponent > 255 || (top > 23 && n.m > largest << (top - 23));
    return over ? kSpuSingleOverflow | kSpuSingleDiffers : uint32_t(kSpuSingleDiffers);
}
template <SPUWhole* Whole> [[gnu::noinline]] inline void spu_note_words(SPURegister& fpscr, const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    for (int i = 0; i < 4; ++i) fpscr.u32[i] |= spu_cut_flags(Whole(ra.u32[i], rb.u32[i], rc.u32[i]));
}

// Ones where the exponent is 0 or 255. For all other results the words need not be done again: nothing has happened to them.
inline SPULanesU32 spu_at_an_end(const SPURegister& r) { return (SPULanesU32)((spu_u32(r) & kSpuLargest) - 0x00800000u > 0x7EFFFFFFu); }
// kSpuSingleDiffers for an operand that is another number to IEEE. A zero is not.
inline SPULanesU32 spu_unlike_ieee(const SPURegister& r) { return spu_at_an_end(r) & (SPULanesU32)((spu_u32(r) & kSpuLargest) != 0) & uint32_t(kSpuSingleDiffers); }

template <SPUWhole* Whole> inline SPURegister spu_noted(const SPURegister& r, SPURegister& fpscr, const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    fpscr = spu_from(spu_u32(fpscr) | spu_unlike_ieee(ra) | spu_unlike_ieee(rb) | spu_unlike_ieee(rc));
    if (spu_any(spu_at_an_end(r))) [[unlikely]] spu_note_words<Whole>(fpscr, ra, rb, rc);
    return r;
}
template <SPUWhole* Whole> inline SPURegister spu_noted(const SPURegister& r, SPURegister& fpscr, const SPURegister& ra, int32_t i8) {         // from an integer, of which every one is fine
    if (spu_any(spu_at_an_end(r))) [[unlikely]] spu_note_words<Whole>(fpscr, ra, spu_from(spu_all32(uint32_t(i8))), ra);
    return r;
}

#define SPU_NOTED_FORMS \
    inline SPURegister spu_fa(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) { return spu_noted<whole::fa>(spu_fa(ra, rb), fpscr, ra, rb, rb); } \
    inline SPURegister spu_fs(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) { return spu_noted<whole::fs>(spu_fs(ra, rb), fpscr, ra, rb, rb); } \
    inline SPURegister spu_fm(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) { return spu_noted<whole::fm>(spu_fm(ra, rb), fpscr, ra, rb, rb); } \
    inline SPURegister spu_fma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc, SPURegister& fpscr) { return spu_noted<whole::fma>(spu_fma(ra, rb, rc), fpscr, ra, rb, rc); } \
    inline SPURegister spu_fms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc, SPURegister& fpscr) { return spu_noted<whole::fms>(spu_fms(ra, rb, rc), fpscr, ra, rb, rc); } \
    inline SPURegister spu_fnms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc, SPURegister& fpscr) { return spu_noted<whole::fnms>(spu_fnms(ra, rb, rc), fpscr, ra, rb, rc); } \
    inline SPURegister spu_csflt(const SPURegister& ra, int32_t i8, SPURegister& fpscr) { return spu_noted<whole::csflt>(spu_csflt(ra, i8), fpscr, ra, i8); } \
    inline SPURegister spu_cuflt(const SPURegister& ra, int32_t i8, SPURegister& fpscr) { return spu_noted<whole::cuflt>(spu_cuflt(ra, i8), fpscr, ra, i8); }
namespace fast { SPU_NOTED_FORMS }
namespace exact { SPU_NOTED_FORMS }
#undef SPU_NOTED_FORMS

// ---- the estimates. `fi` has both its registers for operands here, as the document makes no exception for the one of which it only takes the lower bits.
namespace whole {
inline SPUWide fi(uint32_t a, uint32_t estimate, uint32_t) {            // spu_fi, with every digit
    const uint32_t exponent = estimate >> 23 & 0xFF;
    const uint64_t point = uint64_t(0x2000 | (estimate >> 10 & 0x1FFF)) << 19, steps = uint64_t(estimate & 0x3FF) * (a & 0x7FFFF);
    return {estimate & kSpuSign, exponent ? point - steps : 0, int(exponent) - 159};
}
}  // namespace whole
inline SPURegister spu_fi(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) { return spu_noted<whole::fi>(spu_fi(ra, rb), fpscr, ra, rb, rb); }

inline void spu_note_zeros(SPURegister& fpscr, const SPURegister& ra) {
    for (int i = 0; i < 4; ++i) if (!(ra.u32[i] & 0x7F800000u)) fpscr.u32[0] |= kSpuDivideByZero >> (3 - i);
}
inline SPURegister spu_frest(const SPURegister& ra, SPURegister& fpscr) { spu_note_zeros(fpscr, ra); return spu_frest(ra); }
inline SPURegister spu_frsqest(const SPURegister& ra, SPURegister& fpscr) { spu_note_zeros(fpscr, ra); return spu_frsqest(ra); }

}  // namespace nue::legacy::cell_spu
