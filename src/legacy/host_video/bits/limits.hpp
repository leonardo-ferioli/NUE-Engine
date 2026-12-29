// What a header may ask for. The largest level of H.264 (6.2) has this many macroblocks, more than any console could show; one that says more is damaged, and nobody has to
// find the memory for its pictures.
#pragma once
#include <cstdint>

namespace nue::legacy::host_video {

inline constexpr uint32_t kMostMacroblocks = 139264;

}  // namespace nue::legacy::host_video
