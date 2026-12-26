// The Wii as a dol::Guest: 24 + 64 MiB, 729 MHz, the registers at 0x0C000000 and 0x0D000000, IOS behind the latter.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/wii/bridge/ios.hpp"

#include <memory>
#include <string>

namespace nue::legacy::wii {

class Guest {
public:
    static std::unique_ptr<Guest> create(const dol::GuestDesc& desc, std::string* error);
    virtual ~Guest() = default;
    virtual dol::Guest& processor() = 0;
    virtual Ios& ios() = 0;
};
inline dol::GuestDesc guest_desc() { dol::GuestDesc d; d.wii = true; d.bus_clock = 243000000; return d; }
inline constexpr const char* kRecompilerOptions = "slow_above = 0xC0000000\ngather_pipe = 0xCC008000\npoll_loops = true\n";

}  // namespace nue::legacy::wii
