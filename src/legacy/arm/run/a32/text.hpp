// What the default host says when the guest cannot go on.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

namespace nue::legacy::arm {

// Why nothing is at this key, and which option of the recompiler puts something there. One sentence or two, without the registers.
std::string a32_miss_text(A32Context& c, const uint8_t* base, uint32_t key);

}  // namespace nue::legacy::arm
