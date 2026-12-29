// Which multicast groups the guest listens to, as it tells the routers around it.
#pragma once
#include "usernet/bytes.hpp"

#include <functional>

namespace nue::legacy::gamecube::usernet {

// Calls `group` for each one that is entered or left. false: a message that says nothing of the kind.
bool igmp(View message, const std::function<void(uint32_t address, bool in)>& group);

}  // namespace nue::legacy::gamecube::usernet
