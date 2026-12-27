// The two halves of the interpreter: what stays inside the registers, and everything else.
#pragma once
#include "decode/spu_isa.hpp"
#include "nue_legacy/cell_spu/runtime.hpp"

namespace nue::legacy::cell_spu::interp {

// An instruction that computes with registers and FPSCR. False, and nothing done: it is none of these.
bool compute(SPUContext& ctx, const isa::Insn& insn);
// Loads, stores, branches, halts, channels, stops, and words that are no instruction. ctx.pc is the next address already; `pc` is the instruction's.
void control(SPUContext& ctx, const isa::Insn& insn, uint32_t pc);

}  // namespace nue::legacy::cell_spu::interp
