// What the floating-point groups share. Owner: package ppc-float.
//
// The Cell has two units that treat denormal numbers differently: the scalar one computes with them, the vector one takes and gives 0 instead (VSCR[NJ], which its
// system sets). The host has one control register for both. So whoever writes an instruction whose result depends on it says first which unit it belongs to; the switch
// is written only where the code does not know that the host is in that mode already. After a label, a call and a system call nobody knows.
//
// The 750 family has one unit, and FPSCR[NI] says what it does: ppc_write_fpscr sets the host once, and these two write nothing. Nor do they with skip_flush_mode, which
// leaves the host as it is.
#pragma once
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {

void scalar_mode(Emitter& e);           // before scalar arithmetic, comparisons and conversions
void vector_mode(Emitter& e);           // before vector arithmetic on floats, comparisons, estimates and conversions

// Writes `text`, an expression, to the register frD. On the 750 family a single-precision result goes to both halves of it, a double-precision one to the first.
void float_result(Emitter& e, const std::string& text, bool single);
void float_record(Emitter& e);          // Rc: the first four bits of FPSCR go to CR1

bool emit_float_convert(Emitter& e);    // float_convert.cpp: frsp, conversions to and from integers, moves, fsel, the instructions on FPSCR

}  // namespace nue::legacy::ppc::tool
