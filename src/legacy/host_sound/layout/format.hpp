// What this module takes, and what it makes of samples that are none.
#pragma once
#include "layout/fold.hpp"
#include "nue_legacy/host_sound/output.hpp"

#include <cmath>

namespace nue::legacy::host_sound {

inline constexpr uint32_t kLowestRate = 1000, kHighestRate = 384000;

inline bool plays(uint32_t rate) { return rate >= kLowestRate && rate <= kHighestRate; }
inline bool plays(const Format& f) { return plays(f.rate) && (f.channels == 1 || f.channels == 2 || f.channels == 4 || f.channels == 6 || f.channels == 8); }

// Infinite or no number at all: silence. One such sample would stay in every filter after it.
inline float sound(float sample) { return std::isfinite(sample) ? sample : 0; }

}  // namespace nue::legacy::host_sound
