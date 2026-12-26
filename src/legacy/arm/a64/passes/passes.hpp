// Work on the finished text of a 64-bit function. The code is right without it.
#pragma once
#include "a64/analyse/function.hpp"

namespace nue::legacy::arm::tool::a64 {

// options.registers_as_locals and vectors_as_locals: guest registers in local variables between the places where somebody else sees the context (calls, system calls, stops,
// tail calls, resume points). The words of the text for the context are c.x[0] to c.x[31], c.v[0] to c.v[31], c.n, c.z, c.c and c.o. locals.cpp
void registers_to_locals(const CodeFunction& function, bool general, bool vectors, std::string& text);

}  // namespace nue::legacy::arm::tool::a64
