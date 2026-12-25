// The events of C++/CX: a list of delegates that is copied when it changes, so that a program may walk one while others are added.
#include "kernel/api.hpp"
#include "winrt/platform.hpp"

#include <iterator>
#include <vector>

namespace nue::legacy::xone::platform {
namespace {
struct ITargets;
struct EventLock { kernel::SrwLock targets, changes; };         // of the program: one for reading the list, one for replacing it

class Targets final : public Object<Targets, Interface<ITargets>> {
public:
    static constexpr Guid kIids[] = {kIidUnknown};
    struct Entry { GuestRef delegate; uint64_t token; };
    std::vector<Entry> entries;
    Targets() { vtable = xone::vtable_named<Interface<ITargets>, NUE_XONE_IUNKNOWN(Targets)>("event targets"); }
};
Targets* targets_of(void* p) { return static_cast<Targets*>(static_cast<Interface<ITargets>*>(p)); }

class Shared { public: explicit Shared(kernel::SrwLock& l) : lock_(l) { kernel::AcquireSRWLockShared(&l); } ~Shared() { kernel::ReleaseSRWLockShared(&lock_); } private: kernel::SrwLock& lock_; };
class Exclusive { public: explicit Exclusive(kernel::SrwLock& l) : lock_(l) { kernel::AcquireSRWLockExclusive(&l); } ~Exclusive() { kernel::ReleaseSRWLockExclusive(&lock_); } private: kernel::SrwLock& lock_; };

void initialize(void** source) { *source = nullptr; }
void uninitialize(void** source) { if (void* t = std::exchange(*source, nullptr)) targets_of(t)->Release(); }
void* target_array(void* targets, EventLock* lock) {            // the caller passes the value it read before; the list may have changed since, but not gone
    const Shared guard(lock->targets);
    if (targets) targets_of(targets)->AddRef();
    return targets;
}
uint32_t target_count(void* targets) { return targets ? uint32_t(targets_of(targets)->entries.size()) : 0; }
void* target_at(X64Context& c, void* targets, uint32_t index) {
    auto* t = targets_of(targets);
    if (!t || index >= t->entries.size()) raise(c, E_Bounds);
    void* d = t->entries[index].delegate.get();
    add_ref(c, d);
    return d;
}
void replace(void** source, EventLock* lock, Targets* with) {
    void* old;
    { const Exclusive guard(lock->targets); old = std::exchange(*source, with ? with->guest() : nullptr); }
    if (old) targets_of(old)->Release();                        // may destroy delegates, which is the program's code: outside the lock
}
uint64_t add(X64Context& c, void** source, EventLock* lock, void* delegate) {
    if (!delegate) raise(c, E_InvalidArg);
    static std::atomic<uint64_t> next{0x100000001};             // neither half is zero: some programs look at one only
    const uint64_t token = next.fetch_add(1, std::memory_order_relaxed);
    GuestRef held = GuestRef::share(delegate);
    const Exclusive guard(lock->changes);
    auto* list = make<Targets>();
    if (*source) list->entries = targets_of(*source)->entries;
    list->entries.push_back({std::move(held), token});
    replace(source, lock, list);
    return token;
}
void remove(void** source, EventLock* lock, uint64_t token) {
    const Exclusive guard(lock->changes);
    if (!*source) return;
    const auto& old = targets_of(*source)->entries;
    size_t at = 0;
    while (at < old.size() && old[at].token != token) ++at;
    if (at == old.size()) return;
    Targets* list = nullptr;
    if (old.size() > 1) {
        list = make<Targets>();
        for (size_t i = 0; i < old.size(); ++i) if (i != at) list->entries.push_back(old[i]);
    }
    replace(source, lock, list);
}
const Export kExports[] = {
    NUE_VCC("?EventSourceInitialize@Details@Platform@@YAXPEAPEAX@Z", initialize), NUE_VCC("?EventSourceUninitialize@Details@Platform@@YAXPEAPEAX@Z", uninitialize),
    NUE_VCC("?EventSourceAdd@Details@Platform@@YA?AVEventRegistrationToken@Foundation@Windows@@PEAPEAXPEAUEventLock@12@PE$AAVDelegate@2@@Z", add),
    NUE_VCC("?EventSourceRemove@Details@Platform@@YAXPEAPEAXPEAUEventLock@12@VEventRegistrationToken@Foundation@Windows@@@Z", remove),
    NUE_VCC("?EventSourceGetTargetArray@Details@Platform@@YAPEAXPEAXPEAUEventLock@12@@Z", target_array), NUE_VCC("?EventSourceGetTargetArraySize@Details@Platform@@YAIPEAX@Z", target_count),
    NUE_VCC("?EventSourceGetTargetArrayEvent@Details@Platform@@YAPEAXPEAXI@Z", target_at),
};
}  // namespace
void add_events() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
