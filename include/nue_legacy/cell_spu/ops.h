// The instructions of the SPU as functions on registers, one per mnemonic, used by the recompiled code, the interpreter and the tests. Owner: package spu-ops.
// SIMD through simde from the start: this is the inner loop of mixers and decoders. Scalar references written from the instruction set document live in the tests.
#pragma once
#include "nue_legacy/cell_spu/context.h"

namespace nue::legacy::cell_spu {

inline SPURegister spu_from(simde__m128i v) { SPURegister r; r.v = v; return r; }
inline simde__m128i spu_reverse_mask() { return simde_mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0); }

// A quadword of the local store: the low four bits of the address are dropped, and it wraps.
inline SPURegister spu_load(const uint8_t* ls, uint32_t address) {
    return spu_from(simde_mm_shuffle_epi8(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(ls + (address & kQuadMask))), spu_reverse_mask()));
}
inline void spu_store(uint8_t* ls, uint32_t address, const SPURegister& r) {
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(ls + (address & kQuadMask)), simde_mm_shuffle_epi8(r.v, spu_reverse_mask()));
}

}  // namespace nue::legacy::cell_spu
