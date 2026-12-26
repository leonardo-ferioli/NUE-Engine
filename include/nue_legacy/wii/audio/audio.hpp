// The Wii's sound on the guest's bus: no ARAM, the microcodes of this console, and what the game sends to the speakers of the remotes.
#pragma once
#include "nue_legacy/dol/audio/audio.hpp"
#include "nue_legacy/dol/bridge/guest.hpp"

#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::wii {

struct AudioDesc { dol::SoundSink* sink = nullptr; /* null: NUE's mixer */ };
class Audio {
public:
    static std::unique_ptr<Audio> create(dol::Guest& guest, const AudioDesc& desc);
    virtual ~Audio() = default;
    virtual dol::DspInterface& dsp() = 0;
};
// The speaker of a remote: 4-bit Yamaha ADPCM as the game sends it in report 0x18. `state`: predictor and step of one speaker, zero at the start.
struct SpeakerState { int32_t predictor = 0, step = 127; };
void decode_speaker(std::span<const uint8_t> adpcm, SpeakerState& state, std::vector<int16_t>& out);

}  // namespace nue::legacy::wii
