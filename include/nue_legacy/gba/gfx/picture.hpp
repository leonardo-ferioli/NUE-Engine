// The picture unit of the Game Boy Advance, drawn on the processor of the host. The picture is a plain array: nue_legacy_lcd shows it.
#pragma once
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {
std::unique_ptr<PictureUnit> create_picture_unit();
}  // namespace nue::legacy::gba
