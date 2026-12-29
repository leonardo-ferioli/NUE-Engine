// ATRAC3plus and ATRAC3, the sound codecs of PlayStation 3 and PSP: from frames of the bitstream to samples. Written for NUE; it knows no console and stands on nothing
// but the C++ library, so that both consoles, and nue::audio later, can use it.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::atrac {

enum class Codec : uint32_t { Atrac3, Atrac3plus };
struct Stream {                                     // what a decoder has to know about the frames
    Codec codec = Codec::Atrac3plus;
    uint32_t channels = 2, rate = 44100;            // 1 to 8 channels without 5 for ATRAC3plus, 1 or 2 for ATRAC3
    uint32_t frame_bytes = 0;                       // every frame has this size; 0: a frame is as long as what `decode` is given
    bool joint_stereo = false;                      // ATRAC3
};
inline constexpr uint32_t frame_samples(Codec codec) { return codec == Codec::Atrac3plus ? 2048 : 1024; }

class Decoder {
public:
    static std::unique_ptr<Decoder> create(const Stream& stream, std::string* error = nullptr);
    virtual ~Decoder() = default;
    // One frame of stream.frame_bytes -> frame_samples() of each channel, interleaved, 1.0 is full scale. false: damaged; `out` is silence then, and the next frame may be right.
    // The channels stand in the order of WAVE files, whatever their order in the bitstream: front left, front right, centre, low frequencies, back left, back right, and then the back
    // centre (7 channels) or the two sides (8). 3 channels are front left, front right and centre; 4 have the back centre behind them.
    virtual bool decode(std::span<const uint8_t> frame, std::span<float> out) = 0;
    virtual void reset() = 0;                       // after a jump: what is left of earlier frames goes
};

// The RIFF files games carry (.at3): the header that cellAtrac and sceAtrac3plus take.
struct File {
    Stream stream;
    uint64_t samples = 0;                           // of each channel, from `fact`; 0: not said
    uint32_t delay = 0;                             // samples to drop at the start: what the encoder put there, and what the decoder is late by
    struct Loop { uint32_t begin = 0, end = 0, count = 0; /* 0: for ever */ };    // samples of the sound itself, after `delay`; `end` is the last one that is played
    std::vector<Loop> loops;
    uint64_t data = 0, data_bytes = 0;              // where the frames lie; data_bytes as the header says, also when `file` holds only the beginning
};
bool parse_at3(std::span<const uint8_t> file, File& out, std::string* error = nullptr);
// The two bytes that describe a stream in PAMF and PSMF containers and in cellAdec's parameters.
bool parse_parameters(uint16_t parameters, Stream& out);

}  // namespace nue::legacy::atrac
