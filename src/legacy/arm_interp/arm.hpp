// ARM state: the condition, and which group a word belongs to by bits 27 to 25 and what they leave open.
#pragma once
#include "data.hpp"
#include "media.hpp"
#include "memory.hpp"
#include "multiply.hpp"
#include "system.hpp"
#include "vfp.hpp"

namespace nue::legacy::arm::interp {

// Condition 15: never, on the ARMv4. From the ARMv5 on a space of its own, of which the ARMv5TE has blx and pld; the coprocessor instructions there have no coprocessor here.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::unconditional(uint32_t w) {
    if ((w >> 25 & 7) == 5) {                                   // blx to a constant: bit 24 is the halfword
        to_ = (pc_ + 8 + uint32_t(int32_t(w << 8) >> 6) + (w >> 23 & 2)) | 1;
        back_ = next();
        return Go::Call;
    }
    if ((w & 0xFD70F000) == 0xF550F000) return (w >> 25 & 1) && ((w >> 4 & 1) || (w & 15) == 15) ? undefined(w) : Go::On;           // pld: a hint to a cache that is not here
    if constexpr (kArch >= 6) return processor(w);
    return undefined(w);
}

template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::arm(uint32_t w) {
    if (const uint32_t cond = w >> 28; cond != 14) {
        if (cond == 15) return kStrict ? unconditional(w) : Go::On;
        if (!holds(cond)) return Go::On;
    }
    switch (w >> 25 & 7) {
        case 0:
            if ((w & 0x90) == 0x90) {
                if (w >> 5 & 3) return extra(w);
                if (!(w >> 24 & 1)) return multiply(w);
                if (!(w & 0x00B00000)) return swap(w);
                if constexpr (kArch >= 6) if (w >> 23 & 1) return exclusive(w);
                return undefined(w);
            }
            if ((w & 0x01900000) != 0x01000000) return data(w);
            // Comparisons without s: what the encoding had to spare. Bits 22 and 21, and 7 to 4
            switch (w >> 4 & 15) {
                case 0: return status(w);
                case 1:
                    if ((w & 0x00600000) == 0x00200000) {       // bx
                        if (kStrict && (w & 0x000FFF00) != 0x000FFF00) return undefined(w);
                        return goes(a32_key(reg(w & 15, 8)), (w & 15) == 15);
                    }
                    if (kStrict && (w & 0x006F0F00) == 0x006F0F00 && (w >> 12 & 15) != 15 && (w & 15) != 15) { c.r[w >> 12 & 15] = a32_clz(c.r[w & 15]); return Go::On; }
                    return undefined(w);
                case 2:                                         // bxj: to Java bytecode, which nobody has switched on
                    if (kArch >= 6 && (w & 0x006FFF00) == 0x002FFF00) return goes(a32_key(reg(w & 15, 8)), (w & 15) == 15);
                    return undefined(w);
                case 3:
                    if (!kStrict || (w & 0x006FFF00) != 0x002FFF00 || (w & 15) == 15) return undefined(w);
                    to_ = a32_key(c.r[w & 15]);                 // blx
                    back_ = next();
                    return Go::Call;
                case 5: return kStrict ? saturate(w) : undefined(w);
                case 8: case 10: case 12: case 14: return kStrict ? halves(w) : undefined(w);
                default: return undefined(w);                   // bkpt is one of them
            }
        case 1: return (w & 0x01900000) == 0x01000000 ? status_constant(w) : data(w);
        case 2: return single(w);
        case 3:
            if (!(w >> 4 & 1)) return single(w);
            if constexpr (kArch >= 6) return media(w);
            return undefined(w);
        case 4: return block(w, w >> 20 & 1, w >> 16 & 15, w & 0xFFFF, w >> 24 & 1, w >> 23 & 1, w >> 21 & 1, w >> 22 & 1);
        case 5:
            to_ = pc_ + 8 + uint32_t(int32_t(w << 8) >> 6);
            if (!(w >> 24 & 1)) return Go::Near;
            back_ = next();
            return Go::Call;
        case 6:
            if constexpr (kArch >= 6) if ((w >> 9 & 7) == 5) return vfp_memory(w);
            return undefined(w);                                // ldc, stc, mcrr, mrrc: the coprocessors that are there have none
        default:
            if (!(w >> 24 & 1)) return coprocessor(w);
            to_ = w & 0xFFFFFF;
            return Go::Svc;
    }
}

}  // namespace nue::legacy::arm::interp
