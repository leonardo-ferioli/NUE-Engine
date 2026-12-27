// Which console a cartridge runs on. Most games for the Color also run on the original and choose by themselves, from the value of register A at their start.
#pragma once

#include "nue_legacy/gb/loader/cartridge.hpp"
#include "nue_legacy/gbc/gbc.hpp"

namespace nue::legacy::gbc {

// `wish`: what the port would like. A cartridge that only runs on the Color gets one; one that knows nothing of it gets the original, since what the Color does with those (palettes chosen by its boot ROM) is not
// here.
inline Model choose_model(const gb::CartridgeInfo& info, Model wish = Model::color) {
    if (info.color_only) return gb::is_color(wish) ? wish : Model::color;
    if (!info.color && gb::is_color(wish)) return Model::original;
    return wish;
}

}  // namespace nue::legacy::gbc
