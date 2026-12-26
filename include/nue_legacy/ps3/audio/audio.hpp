// cellAudio: up to eight ports, each a ring of blocks of 256 samples in the game's memory, mixed every 5.33 ms; and the codecs of the firmware behind cellAdec and
// cellAtrac. The mixer (ports.hpp) knows no guest and is tested alone.
#pragma once
#include "nue_legacy/ps3/audio/ports.hpp"
#include "nue_legacy/ps3/bridge/runtime.hpp"

#include <memory>

namespace nue::legacy::ps3 {

struct AudioDesc { uint32_t channels = 2; /* of the output: 2, 6 or 8 */ audio::Sink* sink = nullptr; /* null: NUE's mixer */ };
class Audio {
public:
    static std::unique_ptr<Audio> create(Runtime& runtime, const AudioDesc& desc);           // adds cellAudio, the sound half of cellAudioOut, cellAdec, cellAtrac
    virtual ~Audio() = default;
};

}  // namespace nue::legacy::ps3
