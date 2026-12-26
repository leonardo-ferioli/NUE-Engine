// The audio processor as the firmware of the console's sound library makes it behave: pipes, the shared structures, 24 voices, the mix.
#pragma once
#include "nue_legacy/n3ds/parts.hpp"

#include <memory>

namespace nue::legacy::n3ds {

// AAC frames that some titles decode on the DSP. NUE has no decoder for them (docs/THIRD_PARTY_N3DS.md): a port can give one. Without it their sound is silence.
class AacDecoder {
public:
    virtual ~AacDecoder() = default;
    virtual bool decode(std::span<const uint8_t> adts, std::vector<int16_t>& left, std::vector<int16_t>& right, uint32_t& rate) = 0;
};
std::unique_ptr<DspDevice> create_dsp(AacDecoder* aac = nullptr);

// Between the thread of the guest and NUE's mixer: 32728.5 frames a second of guest time. fill(): 0 to 1.
class SoundOutput {
public:
    static std::unique_ptr<SoundOutput> create(uint32_t frames = 4096);
    virtual ~SoundOutput() = default;
    virtual size_t push(std::span<const int16_t> interleaved) = 0;
    virtual size_t pull(std::span<int16_t> interleaved) = 0;
    virtual float fill() const = 0;
};

}  // namespace nue::legacy::n3ds
