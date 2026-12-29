#include "machine/clock.hpp"
#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::dol::bridge {
namespace {
constexpr int64_t kSecond = 1000000000;
constexpr int64_t kSuspended = kSecond;             // nobody looked at the clock for so long: the host slept. The guest looks at every loop, and wait() at every slice
constexpr int64_t kSlice = 4000000;                 // how long wait() sleeps before it looks again whether another thread wants something
}  // namespace

RealClock::RealClock(uint64_t rate) : GuestClock(rate), seen_(nue_time_ns()) {}

uint64_t RealClock::now() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const int64_t host = nue_time_ns(), gap = host - seen_;
    if (gap > 0) {
        seen_ = host;
        if (gap < kSuspended) passed_ += uint64_t(gap);
    }
    return passed_ / kSecond * rate() + passed_ % kSecond * rate() / kSecond;
}

bool RealClock::idle() {
    const uint64_t due = next(), time = now();
    if (due <= time) return true;
    int64_t sleep = kSlice;
    if (due != Events::kNever && due - time < rate()) sleep = std::min<int64_t>(sleep, int64_t((due - time) * kSecond / rate()) + 1000);
    nue_sleep_ns(sleep, NUE_SLEEP_PRECISE);         // a coarse sleep may last 15 ms on Windows, and a field of the picture has 16
    return due != Events::kNever;
}

}  // namespace nue::legacy::dol::bridge
