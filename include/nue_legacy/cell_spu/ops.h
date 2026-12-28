// The instructions of the SPU as functions on registers, one per mnemonic, used by the recompiled code, the interpreter and the tests. Owner: package spu-ops.
//
//   r3 = spu_a(r4, r5);        r3 = spu_shufb(r4, r5, r6);        r3 = spu_addx(r4, r5, r3);        r3 = spu_rotmi(r4, -5);        r3 = spu_dfma(r4, r5, r3, ctx.fpscr);
//
// Arguments stand in the order of the instruction's fields: ra, rb, rc, then rt where the instruction reads it as well, then the number, then FPSCR for doubles. A number has the
// value the instruction gives it, as isa::decode() returns it: with its sign, and in bytes for cbd and its like. A function reads its arguments before it writes anything, so the
// result may go to one of them.
//
//   ops/lanes.h        a register as vectors           ops/constant.h   il ila fsmbi ...            ops/integer.h   sums, products, bytes, counts
//   ops/logic.h        bits, fsm, gb                   ops/compare.h    also of asserts, branches   ops/shift.h     shifts and rotations
//   ops/shuffle.h      shufb, cbd cwd cbx ...          ops/estimate.h   frest frsqest fi
//   ops/float.h, ops/convert.h, ops/float_exact.h      single precision: two forms of ten instructions, below
//   ops/float_flags.h  the flags of single precision: spu_fa(ra, rb, fpscr) and its like, for a program that reads them
//   ops/double.h       doubles, FPSCR                  ops/host_mode.h  the state of the host that the fast forms need
//   ops/control.h      links, interrupts, the SPU's own channels: include it where a context and a host are
//
// fa fs fm fma fms fnms csflt cuflt cflts cfltu exist as fast::spu_fa and exact::spu_fa. The fast ones need a thread that holds a FloatMode; then both give the same for every
// operand. spu_fa alone means the fast one, or the exact one in a file that defines SPU_EXACT_FLOAT before it includes this.
#pragma once
#include "nue_legacy/cell_spu/ops/compare.h"
#include "nue_legacy/cell_spu/ops/constant.h"
#include "nue_legacy/cell_spu/ops/convert.h"
#include "nue_legacy/cell_spu/ops/double.h"
#include "nue_legacy/cell_spu/ops/estimate.h"
#include "nue_legacy/cell_spu/ops/float.h"
#include "nue_legacy/cell_spu/ops/float_exact.h"
#include "nue_legacy/cell_spu/ops/float_flags.h"
#include "nue_legacy/cell_spu/ops/host_mode.h"
#include "nue_legacy/cell_spu/ops/integer.h"
#include "nue_legacy/cell_spu/ops/lanes.h"
#include "nue_legacy/cell_spu/ops/logic.h"
#include "nue_legacy/cell_spu/ops/shift.h"
#include "nue_legacy/cell_spu/ops/shuffle.h"

namespace nue::legacy::cell_spu {

#if defined(SPU_EXACT_FLOAT)
using exact::spu_cflts, exact::spu_cfltu, exact::spu_csflt, exact::spu_cuflt, exact::spu_fa, exact::spu_fm, exact::spu_fma, exact::spu_fms, exact::spu_fnms, exact::spu_fs;
#else
using fast::spu_cflts, fast::spu_cfltu, fast::spu_csflt, fast::spu_cuflt, fast::spu_fa, fast::spu_fm, fast::spu_fma, fast::spu_fms, fast::spu_fnms, fast::spu_fs;
#endif

inline simde__m128i spu_reverse_mask() { return simde_mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0); }

// A quadword of the local store: the low four bits of the address are dropped, and it wraps.
inline SPURegister spu_load(const uint8_t* ls, uint32_t address) {
    return spu_from(simde_mm_shuffle_epi8(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(ls + (address & kQuadMask))), spu_reverse_mask()));
}
inline void spu_store(uint8_t* ls, uint32_t address, const SPURegister& r) {
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(ls + (address & kQuadMask)), simde_mm_shuffle_epi8(r.v, spu_reverse_mask()));
}

}  // namespace nue::legacy::cell_spu
