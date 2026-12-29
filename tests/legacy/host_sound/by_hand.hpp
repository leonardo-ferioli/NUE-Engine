// A mixer that nobody asks for sound but the test, so that time is what the test says it is. Voices that play on it are declared after it.
#pragma once
#include "nue/mixer.h"
#include "nue_legacy/host_sound/output.hpp"
#include "nue_test.h"

#include <cstdint>
#include <vector>

struct ByHand {
    nue_mixer mixer = nullptr;
    const uint32_t channels;
    explicit ByHand(uint32_t rate = 48000, uint32_t channels_ = 2) : channels(channels_) {
        nue_mixer_desc d;
        NUE_STRUCT_INIT(&d);
        d.flags = NUE_MIXER_MANUAL;
        d.sample_rate = rate;
        d.channels = channels;
        CHECK(nue_mixer_create(&d, &mixer) >= 0);
        nue::legacy::host_sound::set_mixer(mixer);
    }
    ~ByHand() { nue::legacy::host_sound::set_mixer(nullptr); nue_mixer_destroy(mixer); }
    ByHand(const ByHand&) = delete;
    ByHand& operator=(const ByHand&) = delete;

    std::vector<float> render(uint32_t frames) {
        std::vector<float> out(size_t(frames) * channels, 123.0f);
        CHECK(nue_mixer_render(mixer, out.data(), frames) >= 0);
        return out;
    }
    // Adds to what was heard before.
    void render(uint32_t frames, std::vector<float>& heard) {
        const std::vector<float> more = render(frames);
        heard.insert(heard.end(), more.begin(), more.end());
    }
};

// One channel of an interleaved sound.
inline std::vector<float> channel(const std::vector<float>& sound, uint32_t channels, uint32_t which) {
    std::vector<float> one;
    for (size_t i = which; i < sound.size(); i += channels) one.push_back(sound[i]);
    return one;
}
