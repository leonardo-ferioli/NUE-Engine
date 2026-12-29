#pragma once
#include "nue_legacy/dol/audio/audio.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace nue::legacy::dol::audio {

uint32_t true_rate(uint64_t clock_rate, uint32_t nominal);          // in hertz: 48000 is 48043 on the GameCube
// `host_ns`: the time of the host in nanoseconds, which tests make up.
std::unique_ptr<SoundSink> make_nue_sink(Clock& clock, std::function<uint64_t()> host_ns);

}  // namespace nue::legacy::dol::audio
