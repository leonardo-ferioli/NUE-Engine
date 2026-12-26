// Paired singles and quantised loads and stores of the 750 family, for the generated code (code.h includes it). Owner: package ppc-paired.
//
// GQR: bits 0-2 store type, 8-13 store scale, 16-18 load type, 24-29 load scale. Types 0 float, 4 u8, 5 u16, 6 s8, 7 s16. The scale is a 6-bit signed exponent:
// a load divides by 2^scale, a store multiplies by it, clamps to the type and cuts the fraction off.
#pragma once
#include "nue_legacy/ppc/float.h"
#include "nue_legacy/ppc/memory.h"
