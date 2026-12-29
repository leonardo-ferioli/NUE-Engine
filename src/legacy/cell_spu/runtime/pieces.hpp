// The interpreter as run() needs it: a piece of a program between two pieces of recompiled code. interpret() of runtime.hpp is the same without a place to look at and without a count.
#pragma once
#include "runtime/extent.hpp"

#include <cstdint>

namespace nue::legacy::cell_spu {

// Interprets from ctx.pc: at least one instruction, and then on until `steps` are done, ctx.leave is set, ctx.image_changed has moved, pc has left `extent`, or `known` has a function
// at pc. Returns how many instructions it did. The caller has seen to the host's floating point.
uint64_t interpret_piece(SPUContext& ctx, uint64_t steps, const Extent& extent, const Place& known);

}  // namespace nue::legacy::cell_spu
