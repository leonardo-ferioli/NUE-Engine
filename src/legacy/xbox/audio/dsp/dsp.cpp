// Package xbox-audio-dsp writes this.
#include "dsp/dsp.hpp"

namespace nue::legacy::xbox::audio {

std::unique_ptr<Dsp> Dsp::create(const DspDesc&) { return nullptr; }

}  // namespace nue::legacy::xbox::audio
