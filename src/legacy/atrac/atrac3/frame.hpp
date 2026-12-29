#pragma once
#include "nue_legacy/atrac/atrac.hpp"
#include <memory>

namespace nue::legacy::atrac::three {
std::unique_ptr<Decoder> make_decoder(const Stream& stream);                    // 1 or 2 channels
// 256 lines of one band -> 512 windowed samples, still to be overlapped.
void band_to_time(const float* lines, bool odd_band, float* out);
}  // namespace nue::legacy::atrac::three
