// Deadlines (deadline.hpp). The clocks are those of time/exports.cpp, with the same arithmetic: a title works its moments out from what sceKernelClockGettime
// told it.
#include "threads/deadline.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4::system::threads {
namespace {

enum class Clock { None, Day, Machine, Process };
Clock kind_of(int32_t id) {
    switch (id) {
    case 0: case 9: case 10: case 13: return Clock::Day;
    case 4: case 5: case 7: case 8: case 11: case 12: return Clock::Machine;
    case 1: case 2: case 14: case 15: return Clock::Process;
    default: return Clock::None;
    }
}

}  // namespace

bool clock_exists(int32_t clock) { return kind_of(clock) != Clock::None; }

int64_t deadline_of(const Timespec& moment, int32_t clock) {
    if (moment.seconds > kForever / 1'000'000'000 - 1) return kForever;
    const int64_t at = moment.seconds * 1'000'000'000 + moment.nanoseconds, now = nue_time_ns();
    int64_t by_clock = now, more = 0;
    switch (kind_of(clock)) {
    case Clock::Day:
        by_clock = nue_time_unix_ms() * 1'000'000 + now % 1'000'000;
        more = 1'000'000;                                                // that clock is only right to a millisecond: rather late than early
        break;
    case Clock::Process: by_clock = int64_t(services().process_time_us()) * 1000; break;
    case Clock::Machine: case Clock::None: break;
    }
    if (at <= by_clock) return now;
    const int64_t left = at - by_clock + more;
    return left > kForever - now ? kForever : now + left;
}

int64_t deadline_in(uint32_t microseconds) { return nue_time_ns() + int64_t(microseconds) * 1000; }

}  // namespace nue::legacy::ps4::system::threads
