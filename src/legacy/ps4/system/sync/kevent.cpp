// kqueue and kevent, which take several changes at once and tell what became of each.
#include "sync/event_queue.hpp"
#include "sync/functions.hpp"
#include "sync/objects.hpp"

#include "nue/core.h"

#include <atomic>
#include <cstring>

namespace nue::legacy::ps4::system::sync {
namespace {

// The console's fine timers get their time as the address of one of these: whole seconds, and the rest in units of 2^-64.
struct Bintime { int64_t seconds; uint64_t fraction; };
int32_t read_bintime(KernelEvent& c) {
    if (!c.data) return kEFAULT;
    Bintime b;
    std::memcpy(&b, reinterpret_cast<const void*>(static_cast<uintptr_t>(c.data)), sizeof b);
    if (b.seconds < 0) return kEINVAL;
    c.data = b.seconds > kForever / 1'000'000'000 - 1 ? uint64_t(kForever) : uint64_t(b.seconds) * 1'000'000'000 + ((b.fraction >> 32) * 1'000'000'000 >> 32);
    return 0;
}

int32_t apply(EventQueue& q, KernelEvent c) {
    c.flags = uint16_t(c.flags & ~kEventSystem);
    if (!is_filter(c.filter)) {                                             // processes, signals, asynchronous operations ... the console's kernel has them
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) NUE_LOGW("ps4", "kevent: no events of filter %d", int(c.filter));
        return kEINVAL;
    }
    if (c.filter == kFilterHighResolutionTimer && (c.flags & kEventAdd)) if (const int32_t error = read_bintime(c)) return error;
    return q.change(c);
}

}  // namespace

int32_t kqueue() {
    const int32_t made = add_queue({});
    return made < 0 ? posix_error(-made) : made;
}

int32_t kevent(int32_t queue, const KernelEvent* changes, int32_t change_count, KernelEvent* events, int32_t room, const Timespec* timeout) {
    checkpoint(self());
    const std::shared_ptr<EventQueue> q = queue < 0 ? nullptr : find_queue(uint64_t(queue));
    if (!q) return posix_error(kEBADF);
    if (change_count < 0 || room < 0) return posix_error(kEINVAL);
    if ((change_count && !changes) || (room && !events)) return posix_error(kEFAULT);
    int32_t told = 0;
    for (int32_t i = 0; i < change_count; ++i) {                            // both lists may be the same memory
        const KernelEvent c = changes[i];
        if (!c.filter) continue;
        const int32_t error = apply(*q, c);
        if (!error && !(c.flags & kEventReceipt)) continue;
        if (told == room) {
            if (error) return posix_error(error);                           // no room to tell which one it was: the changes after it are not made
            continue;
        }
        events[told] = c;
        events[told].flags = kEventError;
        events[told].data = uint64_t(error);
        ++told;
    }
    if (told || !room) return told;
    int64_t deadline = kForever;
    if (timeout) {
        if (!threads::valid(timeout)) return posix_error(kEINVAL);
        deadline = deadline_after(*timeout);
    }
    const int32_t n = q->wait(events, room, deadline);
    return n < 0 ? posix_error(-n) : n;
}

}  // namespace nue::legacy::ps4::system::sync
