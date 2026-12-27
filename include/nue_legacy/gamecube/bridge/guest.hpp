// The GameCube as a dol::Guest: 24 MiB, 486 MHz, registers at 0x0C000000, the locked cache at 0xE0000000.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"

#include <memory>
#include <string>

namespace nue::legacy::gamecube {

inline dol::GuestDesc guest_desc() { return {}; }
std::unique_ptr<dol::Guest> make_guest(const dol::GuestDesc& desc, std::string* error);      // the registers as the boot ROM leaves them
inline constexpr const char* kRecompilerOptions = "slow_above = 0xC0000000\ngather_pipe = 0xCC008000\npoll_loops = true\n";      // what the game's configuration needs

}  // namespace nue::legacy::gamecube
