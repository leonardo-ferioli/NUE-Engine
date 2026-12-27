// The text of a function without the saves and restores that have no work left, and with the compilers' helpers written out where they were called.
#pragma once
#include "passes/kept.hpp"

namespace nue::legacy::ppc::tool::passes {

// False, and `text` as it was, when the instructions do not all show in the text: then everything has to stay.
bool leave_saves_out(Unit& unit, const Function& function, const Kept& kept, std::string& text);

}  // namespace nue::legacy::ppc::tool::passes
