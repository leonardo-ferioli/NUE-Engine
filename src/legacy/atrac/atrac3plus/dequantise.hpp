// From the numbers of a block to the lines that the transform takes: scale, noise, and the exchange between the two channels.
#pragma once
#include "block.hpp"
#include <array>

namespace nue::legacy::atrac::plus {

using Lines = std::array<float, kLines>;
// `before` is the same block of the frame before: its gain control has a say in the noise.
void dequantise(const Block& now, const Block& before, std::array<Lines, 2>& out);

}  // namespace nue::legacy::atrac::plus
