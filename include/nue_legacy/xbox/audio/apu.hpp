// The sound of the Xbox: the audio processor (voices, and two DSPs that run the game's effects) and the AC97 link that plays what comes out. DirectSound is part of
// the game and speaks to these registers.
//
//   audio::Sound sound(bridge);
//   bridge.attach(kApuBase, kApuSize, sound.apu());  bridge.attach(kAc97Base, kAc97Size, sound.ac97());
//   sound.start(mixer);                                             // or pull() from a test
#pragma once
#include "nue_legacy/xbox/device.hpp"

#include "nue/mixer.h"

#include <memory>
#include <span>

namespace nue::legacy::xbox::audio {

struct SoundConfig {
    uint32_t channels = 2;                                          // of what the host hears: 2 or 6
    bool dsp = true;                                                // run the programs the game loads into the two DSPs. false: the 32 mix bins go straight to the speakers
};

class Sound {
public:
    explicit Sound(DeviceHost& host, SoundConfig config = {});
    ~Sound();
    Device& apu();
    Device& ac97();
    nue_result start(nue_mixer mixer);                              // a voice of NUE's mixer that pulls
    // The next frames, interleaved floats at 48 kHz. The hardware's time goes on by as much: positions, notifications, interrupts.
    void pull(std::span<float> out);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::audio
