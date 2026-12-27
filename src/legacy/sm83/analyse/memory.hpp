// Code that the program copies to memory, as [[ram_code]] and the traces give it: it is not translated here, but what it calls and jumps to in the ROM is code.
#pragma once

#include "analyse/walk.hpp"

namespace nue::legacy::sm83::recomp {

void follow_memory(const Config& config, Walk& walk, Problems& problems);

}  // namespace nue::legacy::sm83::recomp
