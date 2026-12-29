// The shapes that word lengths and scale factors are told against, the short lists of code tables, and the noise. Data in shapes.inc.
#pragma once
#include <algorithm>
#include <cstdint>

namespace nue::legacy::atrac::plus {
#include "shapes.inc"

// A shape has one number for three zones, from the second three on; the last of its nine serves the rest.
inline constexpr uint32_t kShapeSegments = 9;
inline int32_t below_start(const int8_t (&shape)[kShapeSegments], uint32_t zone) {
    return zone < 3 ? 0 : shape[std::min(zone / 3, kShapeSegments) - 1];
}
}  // namespace nue::legacy::atrac::plus
