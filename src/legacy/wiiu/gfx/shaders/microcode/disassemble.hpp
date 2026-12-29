// Text of the parts of a program, for disassemble() and for messages.
#pragma once
#include "shaders/microcode/program.hpp"

namespace nue::legacy::wiiu::latte::microcode {

std::string text(const Group& g);                  // a line for each instruction, without the number of the group
std::string text(const VertexFetch& f);
std::string text(const TextureFetch& f);
std::string text(const MemoryRead& r);
std::string text(const Cf& c);                     // without the clause
void append(std::string& to, const char* format, ...);

}  // namespace nue::legacy::wiiu::latte::microcode
