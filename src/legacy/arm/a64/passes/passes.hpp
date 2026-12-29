// Work on the finished text of a 64-bit function. The code is right without it.
#pragma once
#include "a64/analyse/function.hpp"

namespace nue::legacy::arm::tool::a64 {

// Guest registers in local variables between the places where somebody else sees the context, for who calls the emitter without the tool: options.registers_as_locals and
// vectors_as_locals of the Options. Six general registers with the flags, eight vector registers, nothing taken for granted about calls. The tool itself runs the pass
// when all functions are written (tool/keep.cpp), with what its options say. locals.cpp has the words; how it works: tool/locals/README.md.
void registers_to_locals(const CodeFunction& function, bool general, bool vectors, std::string& text);

}  // namespace nue::legacy::arm::tool::a64
