// Threads that sleep until a signal comes.
#include "exceptions/functions.hpp"
#include "exceptions/state.hpp"
#include "threads/deadline.hpp"
#include "threads/wait_queue.hpp"

#include "nue/core.h"

#include <limits>

namespace nue::legacy::ps4::system::exceptions {
namespace {

uint64_t handled(Pthread& t) {
    State& all = state();
    std::lock_guard lock(all.mutex);
    return all.of(t).handled;
}

// Another mask for a while. It goes back also when a handler ends the thread or jumps away.
class OtherMask {
public:
    OtherMask(Pthread& t, const SignalSet& mask) : thread_(t) {
        State& all = state();
        std::lock_guard lock(all.mutex);
        SignalSet& blocked = all.of(t).blocked;
        before_ = blocked;
        blocked = mask;
    }
    ~OtherMask() {
        State& all = state();
        std::lock_guard lock(all.mutex);
        all.of(thread_).blocked = before_;
    }
    OtherMask(const OtherMask&) = delete;
    OtherMask& operator=(const OtherMask&) = delete;
private:
    Pthread& thread_;
    SignalSet before_;
};

// While it lives, these signals wake the thread and go to no handler.
class Awaited {
public:
    Awaited(Pthread& t, const SignalSet& wanted) : thread_(t) { set(wanted); }
    ~Awaited() { set({}); }
    Awaited(const Awaited&) = delete;
    Awaited& operator=(const Awaited&) = delete;
private:
    void set(const SignalSet& wanted) {
        State& all = state();
        std::lock_guard lock(all.mutex);
        all.of(thread_).awaited = wanted;
    }
    Pthread& thread_;
};

bool take(Pthread& t, const SignalSet& wanted, SignalInfo& out) {
    State& all = state();
    std::lock_guard lock(all.mutex);
    ThreadSignals& mine = all.of(t);
    SignalSet others = mine.pending, here = mine.pending;
    others.remove(wanted);
    here.remove(others);
    const int32_t signal = here.first();
    if (!signal) return false;
    out = {};
    out.signal = signal;
    out.code = mine.arrivals[signal].code;
    out.value = mine.arrivals[signal].value;
    mine.arrivals.erase(signal);
    mine.pending.remove(signal);
    return true;
}

int32_t wait(const SignalSet& wanted, int64_t deadline, bool handlers_end_it, SignalInfo& out) {               // 0 or an errno
    Pthread& t = self();
    cancellation_point(t);
    const uint64_t before = handled(t);
    int32_t error = 0;
    {
        const Awaited awaited(t, wanted);
        Waiter w(t);
        while (!take(t, wanted, out)) {
            const Parked how = park(w, deadline);
            cancellation_point(t);
            if (take(t, wanted, out)) break;
            if (how == Parked::TimedOut) { error = kEAGAIN; break; }
            if (handlers_end_it && handled(t) != before) { error = kEINTR; break; }
        }
    }
    deliver_pending(t);                                                     // one of those awaited may have come a second time
    return error;
}

}  // namespace

int32_t suspend_until_signal(const SignalSet* mask) {
    if (!mask) return posix_error(kEFAULT);
    Pthread& t = self();
    cancellation_point(t);
    const uint64_t before = handled(t);
    {
        const OtherMask other(t, without_the_two(*mask));
        Waiter w(t);
        for (;;) {
            deliver_pending(t);
            if (handled(t) != before) break;
            park(w);
            cancellation_point(t);
        }
    }
    deliver_pending(t);
    return posix_error(kEINTR);
}

int32_t wait_for_signal(const SignalSet* wanted, int32_t* out) {
    if (!wanted || !out) return kEFAULT;
    SignalInfo info;
    if (const int32_t error = wait(*wanted, kForever, false, info)) return error;
    *out = info.signal;
    return 0;
}
int32_t wait_for_information(const SignalSet* wanted, SignalInfo* out) {
    if (!wanted) return posix_error(kEFAULT);
    SignalInfo info;
    if (const int32_t error = wait(*wanted, kForever, true, info)) return posix_error(error);
    if (out) *out = info;
    return info.signal;
}
int32_t wait_with_limit(const SignalSet* wanted, SignalInfo* out, const Timespec* limit) {
    if (!wanted) return posix_error(kEFAULT);
    if (!limit) return wait_for_information(wanted, out);
    if (!threads::valid(limit)) return posix_error(kEINVAL);
    constexpr int64_t kLong = std::numeric_limits<int64_t>::max() / 4;      // of nanoseconds: 73 years, and no sum of two overflows
    const int64_t wait_ns = limit->seconds >= kLong / 1'000'000'000 ? kLong : limit->seconds * 1'000'000'000 + limit->nanoseconds;
    SignalInfo info;
    if (const int32_t error = wait(*wanted, nue_time_ns() + wait_ns, true, info)) return posix_error(error);
    if (out) *out = info;
    return info.signal;
}

}  // namespace nue::legacy::ps4::system::exceptions
