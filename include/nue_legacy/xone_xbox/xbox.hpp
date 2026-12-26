// The console's own classes for an Xbox One title, Windows.Xbox: who plays, their controllers, their saves. A module of its own next to nue::legacy_xone
// (docs/LEGACY_XONE_XBOX.md).
//
//   xone::xbox::add_xbox();                                // before load_image, after xone::configure: the profile's name and the folder of the saves are there
//
// The console it shows is one without a connection: there is one local profile, signed in on the console and in no service. Nothing here opens a connection.
#pragma once
#include <cstdint>

namespace nue::legacy::xone::xbox {

struct XboxConfig {
    bool user_present = true;                       // the profile is there when the title starts
    uint64_t save_quota = 256ull << 20;             // bytes that the saves of the profile may take
};
void add_xbox(const XboxConfig& config = {});

// The profile leaves, or comes back: the title hears of it. From any thread.
void set_user_present(bool present);

}  // namespace nue::legacy::xone::xbox
