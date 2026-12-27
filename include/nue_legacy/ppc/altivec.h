// The vector unit of the Cell for the generated code (code.h includes it). Owner: package ppc-altivec.
//
// Each instruction is a function with its name, `ppc_` before it: registers are its arguments in the order the assembler has them, numbers are template arguments.
//
//   ctx.v3 = ppc_vperm(ctx.v4, ctx.v5, ctx.v6);        ctx.v3 = ppc_vsldoi<8>(ctx.v4, ctx.v5);        ctx.v3 = ppc_vaddsws(ctx.vscr, ctx.v4, ctx.v5);
//
//   altivec/lanes.h        a register as lanes, CR6, SAT              altivec/integer.h    add, subtract, compare, shift, average, logic
//   altivec/multiply.h     products and sums across elements          altivec/permute.h    merge, pack, unpack, permute, splat, shifts of the whole register
//   altivec/float.h        arithmetic, conversions, the unit's mode   altivec/estimates.h  vrefp, vrsqrtefp, vlogefp, vexptefp
//   altivec/memory.h       lvx, lvlx, lvsl and the stores: the PPC_GUEST_V* macros
//
// A register holds its 16 bytes in reverse order (types.h): byte 0 of the guest is the last lane. So the "even" elements of vmuleub are the odd lanes, and the first
// half of a merge or an unpack is the upper one. The lanes are clang's vectors, which become one instruction on either host; simde stands where they have no word for it.
// tests/legacy/ppc/altivec/README.md says where results differ from the console.
#pragma once
#include "nue_legacy/ppc/altivec/estimates.h"
#include "nue_legacy/ppc/altivec/float.h"
#include "nue_legacy/ppc/altivec/integer.h"
#include "nue_legacy/ppc/altivec/lanes.h"
#include "nue_legacy/ppc/altivec/memory.h"
#include "nue_legacy/ppc/altivec/multiply.h"
#include "nue_legacy/ppc/altivec/permute.h"
