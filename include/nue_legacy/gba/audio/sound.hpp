// The sound of the Game Boy Advance: four tone channels, two sample FIFOs, the mix. It makes samples and nothing else: whoever runs the machine takes them (take()) and
// hands them to nue_legacy/host_sound/output.hpp, which keeps the console's clock and the sound card's together.
#pragma once
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {

std::unique_ptr<SoundUnit> create_sound_unit();

}  // namespace nue::legacy::gba
