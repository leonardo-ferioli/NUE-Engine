#include "analyse/passes.hpp"

namespace nue::legacy::x86::tool {

FlagUse find_flag_use(Unit&, const Function&) { return {{}, X86_ARITHMETIC}; }      // package x86-speed

}  // namespace nue::legacy::x86::tool
