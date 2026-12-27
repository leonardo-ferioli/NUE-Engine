#include "nue_legacy/ps4/bridge/sound_decoder.hpp"

#include <atomic>

namespace nue::legacy::ps4 {
namespace { std::atomic<MakeSoundDecoder> g_make{nullptr}; }

void set_sound_decoder(MakeSoundDecoder make) { g_make = make; }
std::unique_ptr<SoundDecoder> open_sound_decoder(std::span<const uint8_t> audio_specific_config) {
    const MakeSoundDecoder make = g_make;
    return make ? make(audio_specific_config) : nullptr;
}

}  // namespace nue::legacy::ps4
