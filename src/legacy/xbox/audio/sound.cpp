#include "nue_legacy/xbox/audio/apu.hpp"

#include <algorithm>

namespace nue::legacy::xbox::audio {

// package xbox-audio-voices
struct Sound::Impl {
    struct Silent final : Device {
        uint32_t read(uint32_t, uint32_t) override { return 0; }
        void write(uint32_t, uint32_t, uint32_t) override {}
    } apu, ac97;
};
Sound::Sound(DeviceHost&, SoundConfig) : impl_(std::make_unique<Impl>()) {}
Sound::~Sound() = default;
Device& Sound::apu() { return impl_->apu; }
Device& Sound::ac97() { return impl_->ac97; }
nue_result Sound::start(nue_mixer) { return NUE_ERR_UNSUPPORTED; }
void Sound::pull(std::span<float> out) { std::fill(out.begin(), out.end(), 0.0f); }

}  // namespace nue::legacy::xbox::audio
