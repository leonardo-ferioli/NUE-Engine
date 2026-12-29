// What a frame of ATRAC3 says about one channel. 1024 lines: 4 bands of 256.
#pragma once
#include "../common/bit_reader.hpp"
#include "../common/gain.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::three {

inline constexpr uint32_t kBands = 4, kBandLines = 256, kLines = kBands * kBandLines;

struct SoundUnit {
    uint32_t bands = 0;                                 // that have lines
    std::array<GainCurve, kBands> gain{};
    std::array<float, kLines> line{};                   // with their scale; 32768 is full scale
};
// false: the frame is damaged. `mark_bits` and `mark`: how the unit begins. Reading past the end is not noticed here: BitReader::overrun() tells.
bool read_sound_unit(BitReader& in, uint32_t mark_bits, uint32_t mark, SoundUnit& out);

// `count` numbers as whole steps. `selector` 1-7 says how fine they are; 1 codes them in pairs, so `count` is even there.
void read_mantissas(BitReader& in, uint32_t selector, bool fixed_length, int32_t* out, uint32_t count);

}  // namespace nue::legacy::atrac::three
