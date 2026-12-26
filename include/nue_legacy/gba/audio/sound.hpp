// The sound of the Game Boy Advance: four tone channels, two sample FIFOs, the mix. And the way to NUE's mixer.
#pragma once
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {

std::unique_ptr<SoundUnit> create_sound_unit();

// A ring between the thread of the guest, which makes samples as guest time passes, and NUE's mixer, which asks for them. fill(): how full it is, 0 to 1. The program
// lets the guest run a little faster or slower to keep it near the middle.
class SoundOutput {
public:
    static std::unique_ptr<SoundOutput> create(uint32_t rate, uint32_t frames = 4096);
    virtual ~SoundOutput() = default;
    virtual size_t push(std::span<const int16_t> interleaved) = 0;                          // frames taken
    virtual size_t pull(std::span<int16_t> interleaved) = 0;                                // always all of it: silence for what is missing
    virtual float fill() const = 0;
};

}  // namespace nue::legacy::gba
