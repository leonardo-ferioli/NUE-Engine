// _umtx_op: which operation it is, and the plain ones, that wait for a word to be another one.
#include "sync/umtx.hpp"
#include "sync/address_wait.hpp"
#include "sync/functions.hpp"
#include "sync/objects.hpp"

namespace nue::legacy::ps4::system::sync {
namespace {

bool waits(int32_t operation) {
    switch (operation) {
    case kUmtxLock: case kUmtxWait: case kUmtxMutexLock: case kUmtxConditionWait: case kUmtxWaitInteger: case kUmtxReadLock: case kUmtxWriteLock:
    case kUmtxWaitIntegerPrivate: case kUmtxMutexWait: case kUmtxSemaphoreWait: return true;
    default: return false;
    }
}
int64_t from_now(const Timespec* time) { return !time ? kForever : time->seconds < 0 ? 0 : deadline_after(*time); }

template <class T> int32_t wait_for_word(void* object, uint64_t value, int64_t deadline) {
    return wait_at(object, At::Word, deadline, [=] { return uint64_t(word_at<T>(object).load()) == value; });
}
int32_t wake_word(void* object, uint64_t most) {
    AddressPlace& place = place_of(object);
    std::lock_guard lock(place.guard);
    const int32_t n = int32_t(most);
    wake_at(place, object, At::Word, n < 1 ? 1 : uint32_t(n));              // for zero the kernel wakes one, too
    return 0;
}

int32_t condition_wait(Ucond* c, Umutex* m, uint64_t how, const Timespec* time) {
    if (!m) return kEFAULT;
    const int32_t clock = how & kClockGiven ? int32_t(c->clock) : 0;
    if (!threads::clock_exists(clock)) return kEINVAL;
    const bool moment = time && (how & kMomentGiven);
    return ucond_wait(c, m, !moment ? from_now(time) : time->seconds < 0 ? 0 : threads::deadline_of(*time, clock));
}

}  // namespace

int32_t umtx_op(void* object, int32_t operation, uint64_t value, void* first, void* second) {
    checkpoint(self());
    if (operation < kUmtxLock || operation > kUmtxWakeManyPrivate) return kEINVAL;
    if (!object) return kEFAULT;
    const auto* const time = waits(operation) ? static_cast<const Timespec*>(second) : nullptr;
    if (time && (time->nanoseconds < 0 || time->nanoseconds >= 1'000'000'000)) return kEINVAL;
    auto* const mutex = static_cast<Umutex*>(object);
    auto* const condition = static_cast<Ucond*>(object);
    auto* const rwlock = static_cast<Urwlock*>(object);
    auto* const semaphore = static_cast<Usemaphore*>(object);
    switch (operation) {
    case kUmtxLock: return umtx_lock(static_cast<uint64_t*>(object), value, from_now(time));
    case kUmtxUnlock: return umtx_unlock(static_cast<uint64_t*>(object), value);
    case kUmtxWait: return wait_for_word<uint64_t>(object, value, from_now(time));
    case kUmtxWaitInteger: case kUmtxWaitIntegerPrivate: return wait_for_word<uint32_t>(object, value, from_now(time));
    case kUmtxWake: case kUmtxWakePrivate: return wake_word(object, value);
    case kUmtxWakeManyPrivate:
        for (int32_t i = 0; i < int32_t(value); ++i) wake_word(static_cast<void**>(object)[i], INT32_MAX);
        return 0;
    case kUmtxMutexTryLock: return umutex_lock(mutex, kForever, Umode::Try);
    case kUmtxMutexLock: return umutex_lock(mutex, from_now(time), Umode::Lock);
    case kUmtxMutexWait: return umutex_lock(mutex, from_now(time), Umode::Wait);
    case kUmtxMutexUnlock: return umutex_unlock(mutex);
    case kUmtxMutexWake: return umutex_wake(mutex);
    case kUmtxSetCeiling: return umutex_set_ceiling(mutex, uint32_t(value), static_cast<uint32_t*>(first));
    case kUmtxConditionWait: return condition_wait(condition, static_cast<Umutex*>(first), value, time);
    case kUmtxConditionSignal: return ucond_signal(condition, false);
    case kUmtxConditionBroadcast: return ucond_signal(condition, true);
    case kUmtxReadLock: return urwlock_read(rwlock, uint32_t(value), from_now(time));
    case kUmtxWriteLock: return urwlock_write(rwlock, from_now(time));
    case kUmtxRwUnlock: return urwlock_unlock(rwlock);
    case kUmtxSemaphoreWait: return usem_wait(semaphore, from_now(time));
    case kUmtxSemaphoreWake: return usem_wake(semaphore);
    }
    return kEINVAL;
}

int32_t _umtx_op(void* object, int32_t operation, uint64_t value, void* first, void* second) {
    const int32_t error = umtx_op(object, operation, value, first, second);
    return error ? posix_error(error) : 0;
}

}  // namespace nue::legacy::ps4::system::sync
