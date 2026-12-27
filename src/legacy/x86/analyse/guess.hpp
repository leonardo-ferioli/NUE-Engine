// What makes an address that no code leads to look like the beginning of a function.
#pragma once
#include "analyse/passes.hpp"

namespace nue::legacy::x86::tool {

// Nothing runs into this address: before it stands int3, a return, a jump, a table, or space filled with nop behind one of these, or the section begins here.
bool follows_an_end(const Discovery& found, uint32_t address);
// The same, and it is aligned as compilers align functions or stands behind int3.
bool begins_a_function(const Discovery& found, uint32_t address);
// Eight letters in a row: a text.
bool reads_as_text(const Program& program, uint32_t address);
// Every path from there stays in instructions of this processor, calls code, and meets what is known already only where an instruction begins. `strict`: for an address that
// is hardly more than a number. Then what it calls has to look like a function too, and what compilers do not write counts against it.
bool reads_as_code(const Discovery& found, uint32_t address, bool strict);

}  // namespace nue::legacy::x86::tool
