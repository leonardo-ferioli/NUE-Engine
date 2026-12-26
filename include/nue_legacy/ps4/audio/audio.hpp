// The sound of a PlayStation 4 title: libSceAudioOut (ports of PCM), libSceAjm (codec jobs), libSceNgs2 (synthesiser), libSceAudio3d, over nue::audio's mixer.
//
//   nue::legacy::ps4::add_audio();                         before load_module. nue_init with the audio subsystem first; without a device the title plays to nobody, at its pace
#pragma once
#include "nue/mixer.h"

#include <cstdint>

namespace nue::legacy::ps4 {

struct AudioConfig {
    nue_mixer mixer = nullptr;            // the program's own; null: the layer makes one on the machine's default device
    uint32_t channels = 0;                // of the layer's own mixer: 2, 6 or 8. 0: what the device has
    uint32_t latency_ms = 0;              // of the layer's own mixer; 0: the lowest the device holds
    bool silent = false;                  // no device: grains go at the title's pace, and nobody hears them
    bool voice_chat = false;              // sceAudioIn: false answers with silence
};
void add_audio(const AudioConfig& config = {});
void stop_audio();                        // wakes the threads of the title that wait for a grain; the mixer goes if it was the layer's

}  // namespace nue::legacy::ps4
