// The GameCube's sound on the guest's bus: 16 MiB of ARAM, the microcodes of this console, the disc's stream.
#pragma once
#include "nue_legacy/dol/audio/audio.hpp"
#include "nue_legacy/dol/bridge/guest.hpp"

#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::gamecube {

struct AudioDesc { dol::SoundSink* sink = nullptr; /* null: NUE's mixer */ std::function<bool(std::span<uint8_t> block)> stream; /* DiscInterface::stream: 32 bytes as they are on the disc */ };
class Audio {
public:
    static std::unique_ptr<Audio> create(dol::Guest& guest, const AudioDesc& desc);      // attached to the guest's bus: it stays until the guest runs no more
    virtual ~Audio() = default;
    virtual dol::DspInterface& dsp() = 0;
};
// One block of the disc's stream: 32 bytes -> 28 stereo samples, left first. `history` holds two samples of either side, the newer first and left before right, in 1/64 of a
// step; zeros at the start of a track.
void decode_dtk(std::span<const uint8_t, 32> block, int32_t history[4], std::span<int16_t, 56> out);

}  // namespace nue::legacy::gamecube
