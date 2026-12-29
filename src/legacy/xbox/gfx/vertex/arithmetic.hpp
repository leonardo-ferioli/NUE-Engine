// The arithmetic of the chip's vertex unit where it is not that of the host. What it does with zeros, infinities and values that are not numbers was measured on the console
// (docs/THIRD_PARTY_XBOX.md, nxdk_pgraph_tests); README.md of this folder has the list and what is left out.
#pragma once
#include "vertex/code.hpp"

namespace nue::legacy::xbox::gfx::vtx {

// 0 times anything is 0: games divide by a length of 0 and multiply the infinity away.
Val times(Val a, Val b);
Val unit(Val v);                                                    // v / |v|; of a zero vector, a zero vector

// The first `terms` products added, plus w of `b` as it is when `plus_w`.
Val dot_product(Val a, Val b, uint32_t terms, bool plus_w = false);

// The order of MIN, MAX, SLT and SGE is that of the bits: -0 lies below +0, and a value that is not a number lies beyond the infinity of its sign.
Val smaller(Val a, Val b);
Val larger(Val a, Val b);
Val is_below(Val a, Val b);                                         // 1 or 0 by component
Val is_not_below(Val a, Val b);

// The second unit works on one component and gives four; MOV aside.
Val reciprocal(Val x);                                              // RCP
Val reciprocal_clamped(Val x);                                      // RCC: its size stays between 2^-64 and 2^64
Val reciprocal_root(Val x);                                         // RSQ, of |x|
Four exponential(Val x);                                            // EXP: 2^floor(x), x - floor(x), 2^x, 1
Four logarithm_parts(Val x);                                        // LOG, of |x|: exponent, mantissa from 1 to 2, log2, 1
Four lit(Val v);                                                    // LIT: 1, diffuse, specular, 1 from (N.L, N.H, any, power)
Int address(Val x);                                                 // ARL: what A0 holds, kept where adding a row number cannot overflow

}  // namespace nue::legacy::xbox::gfx::vtx
