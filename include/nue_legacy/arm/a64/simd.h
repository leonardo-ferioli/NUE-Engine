// Advanced SIMD and the crypto instructions for recompiled 64-bit code: the names that the emitter's text calls (src/legacy/arm/a64/emit/simd/README.md), a file for each
// kind in simd/. Whole numbers are lanes of clang's vector types; floating point goes through the header set in src/legacy/arm/third_party/totk-pc-recomp, as in float.h.
//
// A register is a value: `c.v[0] = a64_add<uint8_t, 8>(c.v[1], c.v[2])` is add v0.8b, v1.8b, v2.8b. So a form of 64 bits or fewer clears the rest of its register, no
// function knows register numbers, and one group at a time can be replaced, by a host's own instructions for one. A function that takes `c` reads FPCR or writes FPSR.
//
// crc32 is in crc.h: it works on general registers, and integer.cpp writes it.
#pragma once
#include "nue_legacy/arm/a64/float.h"
#include "nue_legacy/arm/a64/simd/convert.h"
#include "nue_legacy/arm/a64/simd/crypto.h"
#include "nue_legacy/arm/a64/simd/integer.h"
#include "nue_legacy/arm/a64/simd/lanes.h"
#include "nue_legacy/arm/a64/simd/number.h"
#include "nue_legacy/arm/a64/simd/saturate.h"
#include "nue_legacy/arm/a64/simd/structure.h"

#include "totk-pc-recomp/undef.h"
