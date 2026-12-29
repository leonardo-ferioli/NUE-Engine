// pthread_cancel and what a thread says about it. The thread ends at its next cancellation point (pthread.hpp), or at its next call of the system if it asked
// for that.
#include "threads/functions.hpp"
#include "threads/life.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::threads {
namespace { enum : int32_t { kEnable = 0, kDisable = 1, kDeferred = 0, kAsynchronous = 2 }; }

int32_t pthread_cancel(uint64_t thread) {
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    { std::lock_guard lock(t->mutex); if (t->finished) return kESRCH; }
    t->cancel_pending = true;
    interrupt(*t);                                          // out of a wait, if it is in one
    if (t == &self()) checkpoint(*t);                       // a thread that cancels itself and may be ended anywhere ends here
    return 0;
}
int32_t pthread_setcancelstate(int32_t state, int32_t* old) {
    if (state != kEnable && state != kDisable) return kEINVAL;
    Pthread& t = self();
    if (old) *old = t.cancel_enabled ? kEnable : kDisable;
    t.cancel_enabled = state == kEnable;
    if (t.cancel_enabled && t.cancel_asynchronous) cancellation_point(t);
    return 0;
}
int32_t pthread_setcanceltype(int32_t type, int32_t* old) {
    if (type != kDeferred && type != kAsynchronous) return kEINVAL;
    Pthread& t = self();
    if (old) *old = t.cancel_asynchronous ? kAsynchronous : kDeferred;
    t.cancel_asynchronous = type == kAsynchronous;
    if (t.cancel_asynchronous) cancellation_point(t);
    return 0;
}
void pthread_testcancel() { cancellation_point(self()); }

}  // namespace nue::legacy::ps4::system::threads
