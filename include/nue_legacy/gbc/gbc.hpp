// What the Game Boy Color adds to the Game Boy, for its modules. Each module of the Color (nue_legacy/gbc/<part>) stands on the one of the same name of the original and adds registers to it; nothing of the
// original asks whether it is on a Color.
#pragma once

#include "nue_legacy/gb/gb.hpp"

namespace nue::legacy::gbc {

using gb::Model;

inline constexpr unsigned kWramBanks = 8, kVramBanks = 2;

// 15 bits, red in the low ones, as the palettes keep them, to 8 bits a channel: the plain conversion that test pictures use. The panel of the console was paler; a port may show it that way.
inline constexpr uint32_t rgba(uint16_t color) {
    const auto wide = [](unsigned v) { return v << 3 | v >> 2; };
    return wide(color & 31) | wide(color >> 5 & 31) << 8 | wide(color >> 10 & 31) << 16 | 0xFF000000u;
}

}  // namespace nue::legacy::gbc
