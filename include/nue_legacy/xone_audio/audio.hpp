// The sound of an Xbox One title. A module of its own next to nue::legacy_xone (docs/LEGACY_XONE_AUDIO.md).
//
//   xone::audio::add_audio();                              // before load_image. nue_init with the audio subsystem first; without it the title plays to nobody
#pragma once
#include <cstdint>

namespace nue::legacy::xone::audio {

struct AudioConfig {
    uint32_t channels = 0;              // of the mix the title makes: 2, 6 or 8. 0: what the machine's device has
    uint32_t latency_ms = 0;            // of the machine's device; 0: the lowest it holds
    bool silent = false;                // no device: the title's sound goes at its pace, and nobody hears it
};
void add_audio(const AudioConfig& config = {});

}  // namespace nue::legacy::xone::audio
