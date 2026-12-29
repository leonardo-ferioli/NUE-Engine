// What a run made, as text that a developer keeps and compares with that of the next run: no times, no paths, always in the same order.
#pragma once
#include "tool/unit.hpp"

namespace nue::legacy::arm::tool {

// The comments in front of the instructions are what tells how many a function has. Counts them into unit.instructions; with `drop` they are gone afterwards, and the
// text is the one that comments = false would have given.
void count_instructions(Unit& unit, bool drop);

std::string statistics(const Unit& unit);               // --stats
std::string function_list(const Unit& unit);            // --list: address, instructions, bytes of C++, registers in locals, the name in C++ and the program's own

// "f_1000: no instruction at 1010 (C4001234)" -> "no instruction at # (#)": what problems and notes have in common. The first sentence without its numbers; an instruction
// that it is about keeps its name and loses its operands.
std::string reason(const std::string& problem);

}  // namespace nue::legacy::arm::tool
