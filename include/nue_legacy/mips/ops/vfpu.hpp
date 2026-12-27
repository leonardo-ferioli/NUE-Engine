// The PSP's vector unit: 128 numbers in eight matrices, prefixes, sums and products, matrices, conversions, functions of quarter turns, random numbers. Called by generated code and by the interpreter.
//
// Each instruction is a function of its name that takes the lanes of its operands (vfpu_lanes.hpp) and the prefixes in force (vfpu_prefix.hpp), and gives back the lanes of its result. How many lanes an instruction works
// on is its first argument where the instruction comes in sizes. What the recompiler writes, and what a prefix does to each instruction: src/legacy/mips/ops_vfpu.md.
#pragma once

#include "nue_legacy/mips/ops/vfpu_arithmetic.hpp"
#include "nue_legacy/mips/ops/vfpu_compare.hpp"
#include "nue_legacy/mips/ops/vfpu_control.hpp"
#include "nue_legacy/mips/ops/vfpu_convert.hpp"
#include "nue_legacy/mips/ops/vfpu_functions.hpp"
#include "nue_legacy/mips/ops/vfpu_lanes.hpp"
#include "nue_legacy/mips/ops/vfpu_matrix.hpp"
#include "nue_legacy/mips/ops/vfpu_memory.hpp"
#include "nue_legacy/mips/ops/vfpu_prefix.hpp"
#include "nue_legacy/mips/ops/vfpu_random.hpp"
