// What the four groups of vector instructions share. Owner: package ppc-altivec.
//
// Nearly every one of them becomes a call of the function with its name (include/nue_legacy/ppc/altivec.h), written from the table of the instructions:
//
//   vperm v3, v4, v5, v6     ctx.v3 = ppc_vperm(ctx.v4, ctx.v5, ctx.v6);
//   vspltisw v3, -5          ctx.v3 = ppc_vspltisw<-5>();
//   vaddsws v3, v4, v5       ctx.v3 = ppc_vaddsws(ctx.vscr, ctx.v4, ctx.v5);        or kPpcNoSat where nobody can see SAT
//
// So an instruction needs no text of its own; its group says what is special about it.
#pragma once
#include "recomp/float_mode.hpp"

namespace nue::legacy::ppc::tool {

// vD = ppc_<function><numbers>(<first>, <registers>), with the operands in the order of the assembler.
void vector_call(Emitter& e, const std::string& function, const std::string& first = "");
void vector_call(Emitter& e);                                           // the function has the instruction's name
void vector_saturate(Emitter& e);                                       // the same, with the place where SAT goes
void vector_compare(Emitter& e, const char* summary = "ppc_vcr6");      // the same, and CR6 for the form with a point

// Before an instruction whose result depends on the vector unit's mode: rounding to the nearest, and VSCR[NJ]. Nothing is written where the text shows that the host is
// in that mode (float_mode.hpp).
void vector_unit(Emitter& e);

bool shows_sat(const Unit& unit);                                       // the program has an mfvscr

}  // namespace nue::legacy::ppc::tool
