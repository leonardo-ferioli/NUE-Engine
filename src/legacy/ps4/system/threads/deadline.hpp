// The title's ways to say how long a wait may take, as a moment of nue_time_ns(), which is what park() takes.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system {

struct Timespec { int64_t seconds, nanoseconds; };

namespace threads {

inline bool valid(const Timespec* t) { return t && t->seconds >= 0 && t->nanoseconds >= 0 && t->nanoseconds < 1'000'000'000; }
bool clock_exists(int32_t clock);
int64_t deadline_of(const Timespec& moment, int32_t clock = 0);          // `moment` by one of the title's clocks (0: the time of day)
int64_t deadline_in(uint32_t microseconds);                              // from now

}  // namespace threads
}  // namespace nue::legacy::ps4::system
