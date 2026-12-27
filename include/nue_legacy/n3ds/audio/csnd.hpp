// The console's plain sound channels (service csnd:SND), which homebrew and system software use without the DSP: 32 channels of PCM, IMA ADPCM, square waves and noise.
#pragma once
#include "nue_legacy/n3ds/parts.hpp"

#include <memory>

namespace nue::legacy::n3ds {
std::unique_ptr<CsndDevice> create_csnd();
}  // namespace nue::legacy::n3ds
