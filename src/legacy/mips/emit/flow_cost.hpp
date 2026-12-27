// What an instruction costs in guest time, for code made with checkpoints: one cycle, and more for the multiplier and the divider, whose results a program waits for. Memory and caches are not counted: a real
// processor of the family is slower than this by a factor that depends on the program.
#pragma once

#include "decode/instruction.hpp"

namespace nue::legacy::mips::recomp {

unsigned cycles(const Instruction& i);

}  // namespace nue::legacy::mips::recomp
