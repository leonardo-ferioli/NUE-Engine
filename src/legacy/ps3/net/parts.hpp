// The parts of this module that another package writes. net.cpp calls them when the network is created.
#pragma once
#include "nue_legacy/ps3/net/net.hpp"

namespace nue::legacy::ps3 {

void add_np(Runtime& runtime, const NetDesc& desc);              // np/    sceNp*, sceNpTrophy, sceNpDrm*

}  // namespace nue::legacy::ps3
