// One decoder of a compressed stream, whatever it is: what libSceAjm's instances and libSceNgs2's voices decode with. codecs/ has the decoders.
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace nue::legacy::ps4::audio {

enum class Codec : uint8_t { Mp3, Atrac9, Aac };           // libSceAjm's numbers are 0, 1 and 2
struct StreamFormat { uint32_t channels = 0, rate = 0, frame_samples = 0 /* per channel, of one frame */, superframe_bytes = 0, frames_in_superframe = 1, bit_rate = 0; };

class Decoder {
public:
    virtual ~Decoder() = default;
    virtual void reset() = 0;                              // as after creation: a new stream of the same kind follows
    virtual StreamFormat format() const = 0;               // all zeros until it is known (MP3 and AAC learn it from the first frame)
    // One frame: reads from `in`, writes interleaved floats to `out` (room for frame_samples * channels). `consumed` bytes and `written` samples per channel say how far
    // it got; false: the data is not of this codec, or damaged, and nothing was written.
    virtual bool decode(std::span<const uint8_t> in, std::span<float> out, uint32_t& consumed, uint32_t& written) = 0;
};
// `configuration`: the four bytes an ATRAC9 stream begins with in its container; empty for the others, or AAC's AudioSpecificConfig. Null: not a codec the layer has, or
// a configuration that is not valid.
std::unique_ptr<Decoder> create_decoder(Codec codec, std::span<const uint8_t> configuration = {});

}  // namespace nue::legacy::ps4::audio
