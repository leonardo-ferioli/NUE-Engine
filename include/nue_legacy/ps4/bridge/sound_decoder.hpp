// The sound of a movie, between two modules that do not know each other: the movie player of the system layer (src/legacy/ps4/system/media) needs AAC, and the decoders are the audio
// module's (src/legacy/ps4/audio/codecs), which offers them here when it is added. Without it a movie plays without sound, at the pace of the clock.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::ps4 {

class SoundDecoder {
public:
    virtual ~SoundDecoder() = default;
    // One access unit of AAC (raw, without ADTS): interleaved floats of all its channels. False: damaged; the next one may be good.
    virtual bool decode(std::span<const uint8_t> unit, std::vector<float>& out, uint32_t& channels, uint32_t& rate) = 0;
    virtual void reset() = 0;                          // after a jump
};
using MakeSoundDecoder = std::unique_ptr<SoundDecoder> (*)(std::span<const uint8_t> audio_specific_config);
void set_sound_decoder(MakeSoundDecoder make);
std::unique_ptr<SoundDecoder> open_sound_decoder(std::span<const uint8_t> audio_specific_config);       // null: nobody decodes it

}  // namespace nue::legacy::ps4
