// Looks a module over the way a driver without mercy would: every id declared once and before it is used, below the bound; the types of what an instruction takes and gives agree; blocks begin with a label and
// end in a branch or a return. It knows the instructions that writer.hpp has names for and calls any other one a mistake. For the tests; the device does not call it.
#pragma once

#include "writer.hpp"

#include <string>

namespace nue::legacy::raster::spirv {

// "" when nothing is wrong, else the first thing that is, with the number of the word where its instruction begins.
std::string check(const Words& module);

}  // namespace nue::legacy::raster::spirv
