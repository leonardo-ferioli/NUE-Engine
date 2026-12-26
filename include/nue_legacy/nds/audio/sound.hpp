// The sound unit of the Nintendo DS: 16 channels, two capture units, the mixer, driven by its registers.
#pragma once
#include "nue_legacy/nds/parts.hpp"

#include <memory>

namespace nue::legacy::nds {

std::unique_ptr<SoundUnit> create_sound_unit();

// Between the guest's thread, which makes 32728.498 frames a second of guest time, and NUE's mixer. fill(): 0 to 1.
class SoundOutput {
public:
    static std::unique_ptr<SoundOutput> create(uint32_t frames = 4096);
    virtual ~SoundOutput() = default;
    virtual size_t push(std::span<const int16_t> interleaved) = 0;
    virtual size_t pull(std::span<int16_t> interleaved) = 0;
    virtual float fill() const = 0;
};

}  // namespace nue::legacy::nds
