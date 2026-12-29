#include "push/pace.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::host_sound {

double Pace::next(double waiting, double wanted, double elapsed) {
    const double part = kMost / (0.4 * wanted);             // of a deviation, for each second: 1/s
    if (!started_) { average_ = wanted; started_ = true; }
    average_ += (waiting - average_) * (elapsed / (0.16 / part + elapsed));
    const double off = average_ - wanted;
    // The integral stands still while the speed is at its limit in the same direction: it would learn from what it cannot change.
    const double asked = part * off + clocks_;
    if (std::fabs(asked) < kMost || (asked > 0) != (off > 0)) clocks_ = std::clamp(clocks_ + part * part / 4 * off * elapsed, -kMost, kMost);
    speed_ = 1 + std::clamp(part * off + clocks_, -kMost, kMost);
    return speed_;
}

}  // namespace nue::legacy::host_sound
