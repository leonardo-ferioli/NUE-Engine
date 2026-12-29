#include "machine/clock.hpp"
#include "machine/note.hpp"

#include <algorithm>

namespace nue::legacy::dol::bridge {

// Two readings in a row differ on the console too, and a program divides by the difference.
uint64_t SteppedClock::read() {
    reached(now() + 1);
    target_ = std::max(target_, now());
    return now();
}

bool SteppedClock::idle() {
    if (next() != Events::kNever) {
        target_ = std::max(target_, next());
        return true;
    }
    if (!told_) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the guest waits and no event is there to end it");
    told_ = true;
    target_ += step_;
    return false;
}

}  // namespace nue::legacy::dol::bridge
