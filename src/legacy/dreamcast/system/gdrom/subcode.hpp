// What stands between the samples of a disc: the track, the time in it and on the disc. In the four forms in which the drive gives it.
#pragma once

#include "unit.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr uint32_t kSubcodeBytes = 100;

// 0: 96 bytes with a bit of the channels in each, 1: the time, 2: the number of the disc in shops, 3: the number of the recording. Byte 1 says what the music does (Unit::audio_code), bytes 2 and 3 how many there are.
// Returns that number, 0 for a form that there is not.
uint32_t subcode(Unit& unit, unsigned form, uint8_t out[kSubcodeBytes]);

}  // namespace nue::legacy::dreamcast::system::gdrom
