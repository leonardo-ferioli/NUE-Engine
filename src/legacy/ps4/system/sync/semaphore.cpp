// The kernel's semaphores: a count up to a maximum, of which a thread may want several at once. Whoever signals hands the units out to the threads that wait,
// in the order the semaphore was made with; one that wants more than there is does not stop the others behind it.
#include "sync/functions.hpp"
#include "sync/objects.hpp"

#include <atomic>

namespace nue::legacy::ps4::system::sync {
namespace {

struct Semaphore {
    std::string name;
    uint32_t attributes = 0;
    int32_t initial = 0, most = 0;
    std::mutex guard;                                                       // for the two below
    WaitQueue waiters;
    int32_t count = 0;
    std::atomic<bool> deleted{false};                                       // under the guard, once and for all
};
Handles<Semaphore>& semaphores() { static auto* h = new Handles<Semaphore>; return *h; }

struct UnitWaiter : ToldWaiter {
    UnitWaiter(Pthread& t, int32_t n) : ToldWaiter(t), need(n) {}
    const int32_t need;
};

int32_t give_handle(uint64_t* out, std::shared_ptr<Semaphore> s) {
    const uint64_t handle = semaphores().add(std::move(s));
    if (!handle) return kENOSPC;
    *out = handle;
    return 0;
}

int32_t create(uint64_t* out, const char* name, uint32_t attributes, int32_t initial, int32_t most, const void* option) {
    if (!out || option || (attributes & ~(kOrders | kShared)) || (attributes & kOrders) == kOrders) return kEINVAL;
    if (initial < 0 || most <= 0 || initial > most) return kEINVAL;
    const auto s = std::make_shared<Semaphore>();
    if (const int32_t error = copy_name(name, s->name)) return error;
    if ((attributes & kShared) && semaphores().find_shared(s->name)) return kEEXIST;
    s->attributes = attributes;
    s->initial = s->count = initial;
    s->most = most;
    return give_handle(out, s);
}

int32_t wait(uint64_t handle, int32_t need, uint32_t* timeout) {
    Pthread& t = self();
    checkpoint(t);
    const std::shared_ptr<Semaphore> s = semaphores().find(handle);
    if (!s) return kESRCH;
    if (need < 1 || need > s->most) return kEINVAL;
    const TimeLeft time(timeout);
    UnitWaiter w(t, need);
    {
        std::lock_guard lock(s->guard);
        if (s->deleted) return kEACCES;
        if (s->count >= need) { s->count -= need; return 0; }
        if (time.none()) return kETIMEDOUT;
        if (s->attributes & kByPriority) s->waiters.push_by_priority(w);
        else s->waiters.push(w);
    }
    const int32_t error = wait_until_told(s->guard, s->waiters, w, time.deadline());
    time.tell(error);
    return error;
}

int32_t signal(uint64_t handle, int32_t units) {
    checkpoint(self());
    const std::shared_ptr<Semaphore> s = semaphores().find(handle);
    if (!s) return kESRCH;
    std::lock_guard lock(s->guard);
    if (units < 1 || units > s->most - s->count) return kEINVAL;
    s->count += units;
    for (Waiter* w = s->waiters.front(); w && s->count;) {
        Waiter* const next = w->next;                                       // w may be gone as soon as it is awake
        const int32_t need = static_cast<UnitWaiter*>(w)->need;
        if (need <= s->count) {
            s->count -= need;
            s->waiters.remove(*w);
            wake(*w);
        }
        w = next;
    }
    return 0;
}

}  // namespace

int32_t sceKernelCreateSema(uint64_t* sema, const char* name, uint32_t attributes, int32_t initial, int32_t most, const void* option) {
    return sce(create(sema, name, attributes, initial, most, option));
}
int32_t sceKernelWaitSema(uint64_t sema, int32_t need, uint32_t* timeout) { return sce(wait(sema, need, timeout)); }
int32_t sceKernelPollSema(uint64_t sema, int32_t need) {
    const std::shared_ptr<Semaphore> s = semaphores().find(sema);
    if (!s) return kernel_error(kESRCH);
    if (need < 1 || need > s->most) return kernel_error(kEINVAL);
    std::lock_guard lock(s->guard);
    if (s->count < need) return kernel_error(kEBUSY);
    s->count -= need;
    return 0;
}
int32_t sceKernelSignalSema(uint64_t sema, int32_t units) { return sce(signal(sema, units)); }

int32_t sceKernelCancelSema(uint64_t sema, int32_t count, int32_t* waiting) {
    const std::shared_ptr<Semaphore> s = semaphores().find(sema);
    if (!s) return kernel_error(kESRCH);
    if (count > s->most) return kernel_error(kEINVAL);
    std::lock_guard lock(s->guard);
    s->count = count < 0 ? s->initial : count;
    const uint32_t n = tell_all(s->waiters, kECANCELED);
    if (waiting) *waiting = int32_t(n);
    return 0;
}

int32_t sceKernelDeleteSema(uint64_t sema) {
    const std::shared_ptr<Semaphore> s = semaphores().take(sema);
    if (!s) return kernel_error(kESRCH);
    std::lock_guard lock(s->guard);
    s->deleted = true;                                                      // for those that opened it by its name
    s->count = 0;
    tell_all(s->waiters, kEACCES);
    return 0;
}

int32_t sceKernelOpenSema(uint64_t* sema, const char* name) {
    std::string wanted;
    if (!sema) return kernel_error(kEINVAL);
    if (const int32_t error = copy_name(name, wanted)) return kernel_error(error);
    std::shared_ptr<Semaphore> s = semaphores().find_shared(wanted);
    return sce(s ? give_handle(sema, std::move(s)) : kENOENT);
}
int32_t sceKernelCloseSema(uint64_t sema) { return semaphores().take(sema) ? 0 : kernel_error(kESRCH); }

}  // namespace nue::legacy::ps4::system::sync
