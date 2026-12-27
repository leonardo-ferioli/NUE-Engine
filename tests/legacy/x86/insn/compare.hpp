// What the processor made of a case against what the recompiled code made of it.
//
// Everything is compared bit for bit but for what a manual leaves open and what the model does not have, and each of these is one rule here:
//   flags           those that are defined after the instruction (Case::flags); after a shift it depends on the count
//   status word     the flags for denormal, overflow, underflow and inexact results never show in the model, and C1 does not say how a result was rounded
//   x87 registers   rounded to a double; a result beyond a double's exponents is not compared, and the run counts as out of range
//   transcendentals one unit in the last place of a double
//   estimates       the error that the manual allows rcpps and rsqrtps
//   NaNs            of two operands that are NaNs either one; on a host that is no x86, any NaN for a NaN
//   denormals       with flush-to-zero on a host that is no x86: not compared where an operand or a result is one
//   images          instruction and data pointers, opcode, MXCSR_MASK, reserved bytes, registers that are empty
#pragma once
#include "input.hpp"

#include <string>

namespace insn {

enum class Verdict { Same, Different, Skipped };

struct Outcome {
    const State& state;
    const uint8_t* window;
};
// `before`: the window as it was. `why` says what differs. `almost`: how many x87 results were one unit away.
Verdict compare(const Case& c, const State& in, const uint8_t* before, const Outcome& want, const Outcome& got, std::string& why, long long& almost);

std::string input_text(const Case& c, const State& in);                 // the registers a case began with, for a report

}  // namespace insn
