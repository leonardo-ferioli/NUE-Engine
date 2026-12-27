// The sound unit of the Nintendo DS: 16 channels, two capture units, the mixer, driven by its registers. It makes samples and nothing else: whoever runs the machine takes
// them (take(), 32728.498 frames a second of guest time) and hands them to nue_legacy/host_sound/output.hpp.
#pragma once
#include "nue_legacy/nds/parts.hpp"

#include <memory>

namespace nue::legacy::nds {

std::unique_ptr<SoundUnit> create_sound_unit();

}  // namespace nue::legacy::nds
