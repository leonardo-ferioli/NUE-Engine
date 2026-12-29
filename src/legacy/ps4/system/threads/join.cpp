// Waiting for a thread's end, or not wanting to.
#include "threads/functions.hpp"
#include "threads/life.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::threads {
namespace {

// While somebody joins a thread nobody else may, and its object does not go.
struct Joining {
    Pthread& t;
    explicit Joining(Pthread& target) : t(target) { ++t.references; }
    ~Joining() {
        { std::lock_guard lock(t.mutex); t.joiner = nullptr; }
        release(t);
    }
};

int32_t join(uint64_t thread, uint64_t* result, int64_t deadline) {
    Pthread& me = self();
    if (!thread) return kEINVAL;
    if (thread == me.handle()) return kEDEADLK;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    Waiter w(me);
    {
        std::lock_guard lock(t->mutex);
        if (t->detached) return kEINVAL;
        if (t->joiner) return kEOPNOTSUPP;
        t->joiner = &w;
    }
    const Joining joining(*t);                              // the handle's own reference is still there: `detached` was false
    uint64_t value = 0;
    cancellation_point(me);
    for (;;) {
        {
            std::lock_guard lock(t->mutex);
            if (t->finished) { value = t->result; t->detached = true; forget(*t); break; }
        }
        const Parked how = park(w, deadline);
        if (how == Parked::Interrupted) cancellation_point(me);
        if (how == Parked::TimedOut) {
            std::lock_guard lock(t->mutex);
            if (!t->finished) return kETIMEDOUT;            // it can still be joined
        }
    }
    release(*t);                                            // the title's handle is nobody's from here on
    if (result) *result = value;
    return 0;
}

}  // namespace

int32_t pthread_join(uint64_t thread, uint64_t* result) { return join(thread, result, kForever); }
int32_t pthread_timedjoin_np(uint64_t thread, uint64_t* result, const Timespec* until) {
    if (!valid(until)) return kEINVAL;
    return join(thread, result, deadline_of(*until));
}

int32_t pthread_detach(uint64_t thread) {
    if (!thread) return kEINVAL;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    {
        std::lock_guard lock(t->mutex);
        if (t->detached || t->joiner) return kEINVAL;
        t->detached = true;
        if (t->finished) forget(*t);
    }
    release(*t);
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
