// Instructions that make a constant. Part of ops.h.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

inline SPURegister spu_ilh(uint32_t i16) { return spu_from(spu_all16(uint16_t(i16))); }
inline SPURegister spu_ilhu(uint32_t i16) { return spu_from(spu_all32(i16 << 16)); }
inline SPURegister spu_il(int32_t i16) { return spu_from(spu_all32(uint32_t(int32_t(int16_t(i16))))); }
inline SPURegister spu_ila(uint32_t i18) { return spu_from(spu_all32(i18 & 0x3FFFF)); }
inline SPURegister spu_iohl(const SPURegister& rt, uint32_t i16) { return spu_from(spu_u32(rt) | spu_all32(i16 & 0xFFFF)); }

// A byte for each of 16 bits. The highest bit is for the guest's first byte, which is the last lane: bit n and lane n belong together.
inline SPURegister spu_fsmbi(uint32_t i16) {
    const SPULanesU8 twice = (SPULanesU8)spu_all32(i16), bits = {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128};
    return spu_from((__builtin_shufflevector(twice, twice, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1) & bits) != 0);
}

}  // namespace nue::legacy::cell_spu
