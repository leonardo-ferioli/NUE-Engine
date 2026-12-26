// Events, mutexes, semaphores, critical sections, slim locks.
#include "kernel/api.hpp"
#include "kernel/address_wait.hpp"

#include <algorithm>

namespace nue::legacy::xone::kernel {

class Mutex final : public Waitable {
public:
    Mutex() : Waitable(Kind::Mutex) {}
    ~Mutex() override { forget_name(this); }
    bool ready(const Thread* thread) const override { return !owner || owner == thread; }
    bool take(Thread* thread) override {
        if (count++ == 0) { owner = thread; thread->owned.push_back(this); references.fetch_add(1); }      // an owned mutex stays alive
        return std::exchange(abandoned, false);
    }
    void release() {
        if (--count) return;
        owner->owned.remove(this);
        owner = nullptr;
        wake(*this);
    }
    Thread* owner = nullptr;
    uint32_t count = 0;
    bool abandoned = false;
};
void abandon_mutexes(Thread& thread, std::vector<Ref<Object>>& drop) {
    while (!thread.owned.empty()) {
        Mutex* m = thread.owned.front();
        m->count = 1;
        m->abandoned = true;
        m->release();
        drop.push_back(Ref<Object>::adopt(m));              // its owner's reference: whoever drops the last one deletes it, outside the lock
    }
}

namespace {

class Semaphore final : public Waitable {
public:
    Semaphore(int32_t count, int32_t maximum) : Waitable(Kind::Semaphore), count(count), maximum(maximum) {}
    ~Semaphore() override { forget_name(this); }
    bool ready(const Thread*) const override { return count > 0; }
    bool take(Thread*) override { --count; return false; }
    int32_t count;
    const int32_t maximum;
};

// Opens the object of that name, or makes one. GetLastError tells which, as in Windows.
template <class T, class Make> Handle create_named(const char16_t* name, Kind kind, Make make) {
    if (!name || !*name) {
        set_last_error(0);
        return open_handle(Ref<T>::adopt(make()));
    }
    std::u16string key(name);
    std::unique_lock lock(names_mutex());
    if (Object* existing = find_name(key)) {
        lock.unlock();
        Ref<Object> object = Ref<Object>::adopt(existing);
        if (object->kind != kind) { set_last_error(ERROR_INVALID_HANDLE_); return 0; }
        set_last_error(ERROR_ALREADY_EXISTS_);
        return open_handle(object);
    }
    Ref<T> object = Ref<T>::adopt(make());
    object->name = std::move(key);
    add_name(object.get());
    lock.unlock();
    set_last_error(0);
    return open_handle(object);
}
Handle create_event(const char16_t* name, bool manual, bool set) { return create_named<Event>(name, Kind::Event, [&] { return new Event(manual, set); }); }
Handle create_mutex(const char16_t* name, bool owned) {
    return create_named<Mutex>(name, Kind::Mutex, [&] {
        auto* m = new Mutex;
        if (owned) { Thread& t = self(); std::lock_guard lock(dispatcher()); m->take(&t); }
        return m;
    });
}
std::u16string wide(const char* text) { return text ? utf16(text) : std::u16string(); }

}  // namespace

Handle CreateEventExW(void*, const char16_t* name, uint32_t flags, uint32_t) { return create_event(name, flags & 1, flags & 2); }
Handle CreateEventW(void*, Bool manual, Bool set, const char16_t* name) { return create_event(name, manual != 0, set != 0); }
Handle CreateEventA(void*, Bool manual, Bool set, const char* name) { return create_event(wide(name).c_str(), manual != 0, set != 0); }
Bool SetEvent(Handle handle) { const auto e = find<Event>(handle, Kind::Event); if (!e) return 0; checkpoint(self()); set_event(*e); return 1; }
Bool ResetEvent(Handle handle) { const auto e = find<Event>(handle, Kind::Event); if (!e) return 0; reset_event(*e); return 1; }

Handle CreateMutexExW(void*, const char16_t* name, uint32_t flags, uint32_t) { return create_mutex(name, flags & 1); }
Handle CreateMutexW(void*, Bool owned, const char16_t* name) { return create_mutex(name, owned != 0); }
Handle CreateMutexA(void*, Bool owned, const char* name) { return create_mutex(wide(name).c_str(), owned != 0); }
Bool ReleaseMutex(Handle handle) {
    const auto m = find<Mutex>(handle, Kind::Mutex);
    if (!m) return 0;
    Thread& t = self();
    bool free = false;
    {
        std::lock_guard lock(dispatcher());
        if (m->owner != &t) return fail(ERROR_NOT_OWNER_);
        free = m->count == 1;
        m->release();
    }
    if (free) Ref<Mutex>::adopt(m.get());
    return 1;
}

Handle CreateSemaphoreExW(void*, int32_t initial, int32_t maximum, const char16_t* name, uint32_t, uint32_t) {
    if (maximum <= 0 || initial < 0 || initial > maximum) { set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
    return create_named<Semaphore>(name, Kind::Semaphore, [&] { return new Semaphore(initial, maximum); });
}
Bool ReleaseSemaphore(Handle handle, int32_t count, int32_t* previous) {
    const auto s = find<Semaphore>(handle, Kind::Semaphore);
    if (!s) return 0;
    if (count <= 0) return fail(ERROR_INVALID_PARAMETER_);
    std::lock_guard lock(dispatcher());
    if (count > s->maximum - s->count) return fail(ERROR_TOO_MANY_POSTS_);
    if (previous) *previous = s->count;
    s->count += count;
    wake(*s);
    return 1;
}

uint32_t WaitForSingleObjectEx(Handle handle, uint32_t milliseconds, Bool) {
    const auto object = find_waitable(handle);
    if (!object) return kWaitFailed;
    Waitable* p = object.get();
    return wait(&p, 1, false, milliseconds);
}
uint32_t WaitForSingleObject(Handle handle, uint32_t milliseconds) { return WaitForSingleObjectEx(handle, milliseconds, 0); }
uint32_t WaitForMultipleObjectsEx(uint32_t count, const Handle* handles, Bool all, uint32_t milliseconds, Bool) {
    if (count == 0 || count > 64) { set_last_error(ERROR_INVALID_PARAMETER_); return kWaitFailed; }
    Ref<Waitable> objects[64];
    Waitable* pointers[64];
    for (uint32_t i = 0; i < count; ++i) {
        objects[i] = find_waitable(handles[i]);
        if (!objects[i]) return kWaitFailed;
        pointers[i] = objects[i].get();
        if (all) for (uint32_t k = 0; k < i; ++k) if (pointers[k] == pointers[i]) { set_last_error(ERROR_INVALID_PARAMETER_); return kWaitFailed; }
    }
    return wait(pointers, count, all != 0, milliseconds);
}
uint32_t WaitForMultipleObjects(uint32_t count, const Handle* handles, Bool all, uint32_t milliseconds) { return WaitForMultipleObjectsEx(count, handles, all, milliseconds, 0); }

Bool CloseHandle(Handle handle) {
    if (handle == kCurrentThread || handle == kInvalidHandle) return 1;
    return close_handle(handle) ? 1 : fail(ERROR_INVALID_HANDLE_);
}

// ---------------------------------------------------------------------------------------------------- critical sections
// Taking and leaving a lock are full barriers on x86, and a title may count on it without knowing: here and below they are acquire and release at once.
// `lock`: -1 free, 0 taken, 1 taken and somebody may be waiting. Free looks as in Windows, and so do the owner and the recursion.
void InitializeCriticalSection(CriticalSection* s) { InitializeCriticalSectionEx(s, 0, 0); }
Bool InitializeCriticalSectionAndSpinCount(CriticalSection* s, uint32_t spin) { return InitializeCriticalSectionEx(s, spin, 0); }
Bool InitializeCriticalSectionEx(CriticalSection* s, uint32_t spin, uint32_t) {
    s->debug = ~0ull;                                       // "no debug information"
    s->lock.store(-1, std::memory_order_relaxed);
    s->recursion = 0;
    s->owner = s->semaphore = 0;
    s->spin = spin & 0x00FFFFFF;
    return 1;
}
void DeleteCriticalSection(CriticalSection* s) { s->debug = s->owner = s->semaphore = s->spin = 0; s->recursion = 0; s->lock.store(0, std::memory_order_relaxed); }

static inline uint64_t load_owner(const CriticalSection* s) { return __atomic_load_n(&s->owner, __ATOMIC_RELAXED); }
static inline void store_owner(CriticalSection* s, uint64_t id) { __atomic_store_n(&s->owner, id, __ATOMIC_RELAXED); }
static inline void pause() {
#if defined(__x86_64__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ volatile("yield");
#endif
}
void EnterCriticalSection(CriticalSection* s) {
    const uint64_t me = self().id;
    int32_t seen = -1;
    if (!s->lock.compare_exchange_strong(seen, 0, std::memory_order_acq_rel, std::memory_order_relaxed)) {
        if (load_owner(s) == me) { ++s->recursion; return; }
        const uint64_t spins = s->spin ? std::min<uint64_t>(s->spin, 4000) : 100;
        bool taken = false;
        for (uint64_t i = 0; i < spins && !taken; ++i) {
            pause();
            seen = -1;
            taken = s->lock.load(std::memory_order_relaxed) == -1 && s->lock.compare_exchange_weak(seen, 0, std::memory_order_acq_rel, std::memory_order_relaxed);
        }
        if (!taken) while (s->lock.exchange(1, std::memory_order_acq_rel) != -1) wait_address(s->lock, 1);
    }
    store_owner(s, me);
    s->recursion = 1;
}
Bool TryEnterCriticalSection(CriticalSection* s) {
    const uint64_t me = self().id;
    int32_t seen = -1;
    if (!s->lock.compare_exchange_strong(seen, 0, std::memory_order_acq_rel, std::memory_order_relaxed)) {
        if (load_owner(s) != me) return 0;
        ++s->recursion;
        return 1;
    }
    store_owner(s, me);
    s->recursion = 1;
    return 1;
}
void LeaveCriticalSection(CriticalSection* s) {
    if (--s->recursion > 0) return;
    store_owner(s, 0);
    if (s->lock.exchange(-1, std::memory_order_acq_rel) == 1) wake_one(s->lock);
}

// ---------------------------------------------------------------------------------------------------- slim locks
// Bit 0: held by a writer. Bit 1: somebody waits. The rest: readers.
void InitializeSRWLock(SrwLock* l) { l->state.store(0, std::memory_order_relaxed); l->unused = 0; }
Bool TryAcquireSRWLockExclusive(SrwLock* l) {
    int32_t s = l->state.load(std::memory_order_relaxed);
    while (!(s & ~2)) if (l->state.compare_exchange_weak(s, s | 1, std::memory_order_acq_rel, std::memory_order_relaxed)) return 1;
    return 0;
}
static void wait_for_lock(SrwLock* l, bool writer) {
    int32_t s = l->state.load(std::memory_order_relaxed);
    if (!(writer ? s & ~2 : s & 1)) return;
    if (!(s & 2) && !l->state.compare_exchange_weak(s, s | 2, std::memory_order_relaxed)) return;
    wait_address(l->state, s | 2);
}
void AcquireSRWLockExclusive(SrwLock* l) {
    for (int i = 0; i < 100; ++i) { if (TryAcquireSRWLockExclusive(l)) return; pause(); }
    while (!TryAcquireSRWLockExclusive(l)) wait_for_lock(l, true);
}
void ReleaseSRWLockExclusive(SrwLock* l) { if (l->state.exchange(0, std::memory_order_acq_rel) & 2) wake_all(l->state); }
Bool TryAcquireSRWLockShared(SrwLock* l) {
    int32_t s = l->state.load(std::memory_order_relaxed);
    while (!(s & 1)) if (l->state.compare_exchange_weak(s, s + 4, std::memory_order_acq_rel, std::memory_order_relaxed)) return 1;
    return 0;
}
void AcquireSRWLockShared(SrwLock* l) {
    for (int i = 0; i < 100; ++i) { if (TryAcquireSRWLockShared(l)) return; pause(); }
    while (!TryAcquireSRWLockShared(l)) wait_for_lock(l, false);
}
void ReleaseSRWLockShared(SrwLock* l) {
    int32_t s = l->state.fetch_sub(4, std::memory_order_acq_rel) - 4;
    if (s == 2 && l->state.compare_exchange_strong(s, 0, std::memory_order_relaxed)) wake_all(l->state);
}

// ---------------------------------------------------------------------------------------------------- condition variables
void InitializeConditionVariable(ConditionVariable* v) { v->sequence.store(0, std::memory_order_relaxed); v->unused = 0; }
void WakeConditionVariable(ConditionVariable* v) { v->sequence.fetch_add(1, std::memory_order_acq_rel); wake_one(v->sequence); }
void WakeAllConditionVariable(ConditionVariable* v) { v->sequence.fetch_add(1, std::memory_order_acq_rel); wake_all(v->sequence); }
template <class Release, class Acquire> static Bool sleep_on(ConditionVariable* v, uint32_t milliseconds, Release release, Acquire acquire) {
    const int32_t seen = v->sequence.load(std::memory_order_acquire);
    release();
    const bool woken = wait_address(v->sequence, seen, milliseconds == kInfinite ? -1 : int64_t(milliseconds) * 1'000'000) || v->sequence.load() != seen;
    acquire();
    return woken ? 1 : fail(1460 /* ERROR_TIMEOUT */);
}
Bool SleepConditionVariableCS(ConditionVariable* v, CriticalSection* s, uint32_t milliseconds) {
    return sleep_on(v, milliseconds, [&] { LeaveCriticalSection(s); }, [&] { EnterCriticalSection(s); });
}
Bool SleepConditionVariableSRW(ConditionVariable* v, SrwLock* l, uint32_t milliseconds, uint32_t flags) {
    if (flags & 1) return sleep_on(v, milliseconds, [&] { ReleaseSRWLockShared(l); }, [&] { AcquireSRWLockShared(l); });
    return sleep_on(v, milliseconds, [&] { ReleaseSRWLockExclusive(l); }, [&] { AcquireSRWLockExclusive(l); });
}

}  // namespace nue::legacy::xone::kernel
