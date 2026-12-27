// What code looks like where a function begins and where it ends, whichever compiler wrote it: CodeWarrior on GameCube and Wii, Green Hills on Wii U, GCC and SN
// Systems on PlayStation 3. The prologues are after decomp-toolkit's `check_prologue_sequence` (docs/THIRD_PARTY_PPC.md), with the 64-bit forms added.
#pragma once
#include "analyse/code.hpp"

namespace nue::legacy::ppc::tool::analysis {

inline constexpr uint32_t kNop = 0x60000000;

// Nothing comes to the next instruction from this one: b, blr, bctr, rfi.
bool ends(const Insn& i);
// stwu r1, -N(r1) and its forms.
bool makes_frame(const Insn& i);
// A function that has a stack frame begins here: it makes it at once, or takes LR and puts it away.
bool prologue(const Code& code, uint32_t address);
// Nothing runs on into this address: it is the first of its section, or what lies before it is the end of something, padding, a table or no instruction.
bool placed_like_a_start(const Code& code, uint32_t address);
// The stack frame was given back just before the branch at this address, as it is before a tail call.
bool leaves_frame(const Code& code, uint32_t branch);

}  // namespace nue::legacy::ppc::tool::analysis
