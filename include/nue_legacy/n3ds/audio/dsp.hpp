// The audio processor as the firmware of the console's sound library makes it behave: pipes, the shared structures, 24 voices, the mix. It makes samples and nothing else:
// whoever runs the title takes them (take(), 32728.5 frames a second of guest time) and hands them to nue_legacy/host_sound/output.hpp.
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

}  // namespace nue::legacy::n3ds
