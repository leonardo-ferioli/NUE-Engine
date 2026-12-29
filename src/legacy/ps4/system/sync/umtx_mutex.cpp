// The mutexes of _umtx_op. The word has the owner's number; its top bit says that somebody waits, and then letting it go is this side's business: free if the
// one that is woken is the last, and else still marked, so that whoever takes it comes back here.
#include "sync/address_wait.hpp"
#include "sync/umtx.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::sync {
namespace {

template <class T> inline constexpr T kAwaited = T(1) << (sizeof(T) * 8 - 1);
static_assert(kAwaited<uint32_t> == kContested);

template <class T> int32_t lock_word(T* word, T me, At kind, int64_t deadline, Umode mode, bool checks) {
    std::atomic<T>& owner = word_at<T>(word);
    int32_t error = 0;
    for (;;) {
        T seen = owner.load(std::memory_order_acquire);
        const bool free = !(seen & ~kAwaited<T>);
        if (free && mode == Umode::Wait) return 0;
        if (free) {
            if (owner.compare_exchange_strong(seen, seen | me, std::memory_order_acq_rel)) return 0;
            continue;
        }
        if (mode != Umode::Wait && checks && (seen & ~kAwaited<T>) == me) return kEDEADLK;
        if (mode == Umode::Try) return kEBUSY;
        if (error) return error;                                            // the time is over, and this was the last look
        error = wait_at(word, kind, deadline, [&] { return owner.compare_exchange_strong(seen, seen | kAwaited<T>, std::memory_order_acq_rel); });
    }
}

// `stays`: marked even with nobody there.
template <class T> int32_t unlock_word(T* word, T me, At kind, bool stays) {
    std::atomic<T>& owner = word_at<T>(word);
    T seen = owner.load(std::memory_order_relaxed);
    if ((seen & ~kAwaited<T>) != me) return kEPERM;
    if (!(seen & kAwaited<T>) && !stays && owner.compare_exchange_strong(seen, T(0), std::memory_order_acq_rel)) return 0;
    AddressPlace& place = place_of(word);
    std::lock_guard lock(place.guard);                                      // the mark is only put on under it
    owner.store((stays || waiting_at(place, word, kind) > 1) ? kAwaited<T> : T(0), std::memory_order_release);
    wake_at(place, word, kind, 1);
    return 0;
}

bool protects(const Umutex* m) { return (m->flags & kProtectsPriority) != 0; }

}  // namespace

int32_t umutex_lock(Umutex* m, int64_t deadline, Umode mode) {
    return lock_word<uint32_t>(&m->owner, self().id, At::Mutex, deadline, mode, (m->flags & kChecksErrors) != 0);
}
int32_t umutex_unlock(Umutex* m) { return unlock_word<uint32_t>(&m->owner, self().id, At::Mutex, protects(m)); }

int32_t umutex_wake(Umutex* m) {
    std::atomic<uint32_t>& owner = word_at<uint32_t>(&m->owner);
    if (owner.load(std::memory_order_acquire) & ~kContested) return 0;      // whoever has it wakes the next one
    AddressPlace& place = place_of(&m->owner);
    std::lock_guard lock(place.guard);
    uint32_t seen = kContested;
    if (waiting_at(place, &m->owner, At::Mutex) <= 1 && !protects(m)) owner.compare_exchange_strong(seen, 0, std::memory_order_acq_rel);
    if (!(owner.load(std::memory_order_acquire) & ~kContested)) wake_at(place, &m->owner, At::Mutex, 1);
    return 0;
}

int32_t umutex_set_ceiling(Umutex* m, uint32_t ceiling, uint32_t* old) {
    if (!protects(m)) return kEINVAL;
    const bool mine = (word_at<uint32_t>(&m->owner).load(std::memory_order_relaxed) & ~kContested) == self().id;
    if (!mine) if (const int32_t error = umutex_lock(m, kForever, Umode::Lock)) return error;
    if (old) *old = m->ceilings[0];
    m->ceilings[0] = ceiling;
    return mine ? 0 : umutex_unlock(m);
}

int32_t umtx_lock(uint64_t* word, uint64_t id, int64_t deadline) { return lock_word<uint64_t>(word, id, At::Lock, deadline, Umode::Lock, false); }
int32_t umtx_unlock(uint64_t* word, uint64_t id) { return unlock_word<uint64_t>(word, id, At::Lock, false); }

}  // namespace nue::legacy::ps4::system::sync
