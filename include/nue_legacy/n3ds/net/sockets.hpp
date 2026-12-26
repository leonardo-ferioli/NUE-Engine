// The sockets of the Nintendo 3DS over those of the host.
#pragma once
#include "nue_legacy/n3ds/parts.hpp"

#include <memory>

namespace nue::legacy::n3ds {
enum class Reach { Nothing, Machine, LocalNetwork, Internet };                              // how far a title gets
std::unique_ptr<SocketProvider> create_sockets(Reach reach);
}  // namespace nue::legacy::n3ds
