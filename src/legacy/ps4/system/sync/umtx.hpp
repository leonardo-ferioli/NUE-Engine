// _umtx_op: the one system call that FreeBSD's thread library is built on, for titles that carry their own. The words are the title's, in FreeBSD 9's layout,
// and its code takes a free lock without coming here. Also for the `syscall` instruction (number 454).
#pragma once
#include "threads/deadline.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::sync {

enum UmtxOperation : int32_t {
    kUmtxLock, kUmtxUnlock, kUmtxWait, kUmtxWake, kUmtxMutexTryLock, kUmtxMutexLock, kUmtxMutexUnlock, kUmtxSetCeiling,
    kUmtxConditionWait, kUmtxConditionSignal, kUmtxConditionBroadcast, kUmtxWaitInteger, kUmtxReadLock, kUmtxWriteLock, kUmtxRwUnlock,
    kUmtxWaitIntegerPrivate, kUmtxWakePrivate, kUmtxMutexWait, kUmtxMutexWake, kUmtxSemaphoreWait, kUmtxSemaphoreWake, kUmtxWakeManyPrivate,
};

// In the owner of a mutex: somebody waits for it. The rest is the thread's number; 0: free.
inline constexpr uint32_t kContested = 0x80000000;
enum UmutexFlag : uint32_t { kChecksErrors = 2, kInheritsPriority = 4, kProtectsPriority = 8 };
struct Umutex { uint32_t owner, flags, ceilings[2], spare[4]; };
enum UcondWait : uint32_t { kMomentGiven = 2, kClockGiven = 4 };            // the time is a point in time, and not from now; by the clock of the variable
struct Ucond { uint32_t has_waiters, flags, clock, spare; };
inline constexpr uint32_t kWriter = 0x80000000, kWritersWait = 0x40000000, kReadersWait = 0x20000000, kReaders = 0x1FFFFFFF, kPrefersReaders = 2;
struct Urwlock { uint32_t state, flags, blocked_readers, blocked_writers, spare[4]; };
struct Usemaphore { uint32_t has_waiters, count, flags; };
static_assert(sizeof(Umutex) == 32 && sizeof(Ucond) == 16 && sizeof(Urwlock) == 32 && sizeof(Usemaphore) == 12);

// 0 or an errno.
int32_t umtx_op(void* object, int32_t operation, uint64_t value, void* first, void* second);

// ---- the operations (umtx_mutex.cpp, umtx_locks.cpp). `deadline`: of nue_time_ns
enum class Umode { Lock, Try, Wait };                                       // Wait: until it looks free, without taking it
int32_t umutex_lock(Umutex* m, int64_t deadline, Umode mode);
int32_t umutex_unlock(Umutex* m);
int32_t umutex_wake(Umutex* m);
int32_t umutex_set_ceiling(Umutex* m, uint32_t ceiling, uint32_t* old);
int32_t umtx_lock(uint64_t* word, uint64_t id, int64_t deadline);           // the oldest kind: the title says who it is, 64 bits
int32_t umtx_unlock(uint64_t* word, uint64_t id);
int32_t ucond_wait(Ucond* c, Umutex* m, int64_t deadline);
int32_t ucond_signal(Ucond* c, bool all);
int32_t urwlock_read(Urwlock* l, uint32_t flags, int64_t deadline);
int32_t urwlock_write(Urwlock* l, int64_t deadline);
int32_t urwlock_unlock(Urwlock* l);
int32_t usem_wait(Usemaphore* s, int64_t deadline);
int32_t usem_wake(Usemaphore* s);

}  // namespace nue::legacy::ps4::system::sync
