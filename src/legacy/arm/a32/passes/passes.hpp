// What is worked out about a function between the analysis and its text, and on the text after it. Each is a file and can be left out: the code is right without.
#pragma once
#include "a32/analyse/function.hpp"

namespace nue::legacy::arm::tool::a32 {

// For every instruction, by address, the flags (kN, kZ, kC, kV of emit/writer.hpp) that somebody may read after it: only those are written. flags.cpp
std::map<uint32_t, uint32_t> live_flags(const CodeFunction& function, const Analysis& analysis, bool every_place_can_leave);

// options.registers_as_locals: guest registers in local variables between the places where the guest leaves the function. Works on the finished text, whose words for the
// context are c.r[0] to c.r[14], c.n, c.z, c.c and c.v; every other use of `c` is a macro or a call that sees all of it. locals.cpp
void registers_to_locals(const CodeFunction& function, std::string& text);

}  // namespace nue::legacy::arm::tool::a32
