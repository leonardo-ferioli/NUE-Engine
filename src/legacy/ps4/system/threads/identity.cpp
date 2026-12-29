// Who a thread is: its handle, its number, its name.
#include "threads/functions.hpp"
#include "threads/life.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/core.h"

#include <cstring>

namespace nue::legacy::ps4::system::threads {

uint64_t pthread_self() { return self().handle(); }
int32_t pthread_equal(uint64_t a, uint64_t b) { return a == b; }
int32_t pthread_getthreadid_np() { return int32_t(self().id); }
int32_t pthread_main_np() { const uint32_t id = self().id; return main_thread_id() == id; }

int32_t pthread_getname_np(uint64_t thread, char* name) {
    if (!thread || !name) return kEINVAL;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    std::lock_guard lock(t->mutex);
    const size_t n = t->name.copy(name, 31);                // a title gives 32 bytes
    name[n] = 0;
    return 0;
}
int32_t pthread_rename_np(uint64_t thread, const char* name) {
    if (!thread) return kEINVAL;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    {
        std::lock_guard lock(t->mutex);
        t->name = name ? name : "";
    }
    // For the debugger and the profiler of the host, where only a thread itself can do it.
    if (t == &self() && current_thread().host) nue_thread_set_current_name(name ? name : "");
    return 0;
}

int32_t pthread_getcpuclockid(uint64_t thread, int32_t* clock) {
    if (!thread || !clock) return kEINVAL;
    if (!from_handle(thread)) return kESRCH;
    *clock = 14;                                            // CLOCK_THREAD_CPUTIME_ID
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
