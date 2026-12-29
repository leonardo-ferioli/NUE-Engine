// Event flags: 64 bits that threads wait for, all of a pattern or any of it. A thread that gets what it waits for may clear bits as it leaves, and it does so
// before the next one in the queue is looked at.
#include "sync/functions.hpp"
#include "sync/objects.hpp"

#include <atomic>

namespace nue::legacy::ps4::system::sync {
namespace {

constexpr uint32_t kSingle = 0x10, kMultiple = 0x20, kHowMany = 0x30;       // whether more than one thread may wait at the same time
enum WaitMode : uint32_t { kAll = 1, kAny = 2, kWhich = 0xF, kClearAll = 0x10, kClearPattern = 0x20 };

struct Flag {
    std::string name;
    uint32_t attributes = 0;
    std::mutex guard;                                                       // for the two below
    WaitQueue waiters;
    uint64_t bits = 0;
    std::atomic<bool> deleted{false};                                       // under the guard, once and for all
};
Handles<Flag>& flags() { static auto* h = new Handles<Flag>; return *h; }

struct PatternWaiter : ToldWaiter {
    PatternWaiter(Pthread& t, uint64_t p, uint32_t m) : ToldWaiter(t), pattern(p), mode(m) {}
    const uint64_t pattern;
    const uint32_t mode;
    uint64_t seen = 0;                                                      // the bits as they were when it got them
};

bool good(uint64_t pattern, uint32_t mode) {
    return pattern && ((mode & kWhich) == kAll || (mode & kWhich) == kAny) && !(mode & ~uint32_t(kWhich | kClearAll | kClearPattern));
}
bool holds(uint64_t bits, uint64_t pattern, uint32_t mode) { return (mode & kWhich) == kAll ? (bits & pattern) == pattern : (bits & pattern) != 0; }
uint64_t after(uint64_t bits, uint64_t pattern, uint32_t mode) { return mode & kClearAll ? 0 : mode & kClearPattern ? bits & ~pattern : bits; }

int32_t give_handle(uint64_t* out, std::shared_ptr<Flag> f) {
    const uint64_t handle = flags().add(std::move(f));
    if (!handle) return kENOSPC;
    *out = handle;
    return 0;
}

int32_t create(uint64_t* out, const char* name, uint32_t attributes, uint64_t bits, const void* option) {
    if (!out || option || (attributes & ~(kOrders | kHowMany | kShared))) return kEINVAL;
    if ((attributes & kOrders) == kOrders || (attributes & kHowMany) == kHowMany) return kEINVAL;
    const auto f = std::make_shared<Flag>();
    if (const int32_t error = copy_name(name, f->name)) return error;
    if (attributes & kShared) {                                             // one that is there already is the same one
        if (std::shared_ptr<Flag> there = flags().find_shared(f->name)) return give_handle(out, std::move(there));
    }
    f->attributes = attributes & kHowMany ? attributes : attributes | kSingle;
    f->bits = bits;
    return give_handle(out, f);
}

// What wait and poll do before any waiting. 0, kEBUSY: not now, or an errno.
int32_t take(Flag& f, uint64_t pattern, uint32_t mode, uint64_t& seen) {    // with the guard
    if (f.deleted) return kEACCES;
    seen = f.bits;
    if (!holds(f.bits, pattern, mode)) return kEBUSY;
    f.bits = after(f.bits, pattern, mode);
    return 0;
}

int32_t wait(uint64_t handle, uint64_t pattern, uint32_t mode, uint64_t* result, uint32_t* timeout) {
    Pthread& t = self();
    checkpoint(t);
    if (!good(pattern, mode)) return kEINVAL;
    const std::shared_ptr<Flag> f = flags().find(handle);
    if (!f) return kESRCH;
    const TimeLeft time(timeout);
    PatternWaiter w(t, pattern, mode);
    int32_t error;
    {
        std::lock_guard lock(f->guard);
        error = take(*f, pattern, mode, w.seen);
        if (error == kEBUSY) {
            if (time.none()) error = kETIMEDOUT;
            else if ((f->attributes & kSingle) && !f->waiters.empty()) error = kEPERM;
            else if (f->attributes & kByPriority) f->waiters.push_by_priority(w);
            else f->waiters.push(w);
        }
    }
    if (error == kEBUSY) {
        error = wait_until_told(f->guard, f->waiters, w, time.deadline());
        if (error == kETIMEDOUT) { std::lock_guard lock(f->guard); w.seen = f->bits; }
        time.tell(error);
    }
    if (result) *result = w.seen;
    return error;
}

void end_waits(Flag& f, int32_t error) {                                    // with the guard
    for (Waiter* w = f.waiters.front(); w; w = w->next) static_cast<PatternWaiter*>(w)->seen = f.bits;
    tell_all(f.waiters, error);
}

}  // namespace

int32_t sceKernelCreateEventFlag(uint64_t* flag, const char* name, uint32_t attributes, uint64_t bits, const void* option) {
    return sce(create(flag, name, attributes, bits, option));
}
int32_t sceKernelWaitEventFlag(uint64_t flag, uint64_t pattern, uint32_t mode, uint64_t* result, uint32_t* timeout) {
    return sce(wait(flag, pattern, mode, result, timeout));
}
int32_t sceKernelPollEventFlag(uint64_t flag, uint64_t pattern, uint32_t mode, uint64_t* result) {
    if (!good(pattern, mode)) return kernel_error(kEINVAL);
    const std::shared_ptr<Flag> f = flags().find(flag);
    if (!f) return kernel_error(kESRCH);
    uint64_t seen = 0;
    std::lock_guard lock(f->guard);
    const int32_t error = take(*f, pattern, mode, seen);
    if (result) *result = seen;
    return sce(error);
}

int32_t sceKernelSetEventFlag(uint64_t flag, uint64_t bits) {
    checkpoint(self());
    const std::shared_ptr<Flag> f = flags().find(flag);
    if (!f) return kernel_error(kESRCH);
    std::lock_guard lock(f->guard);
    f->bits |= bits;
    for (Waiter* w = f->waiters.front(); w;) {
        Waiter* const next = w->next;                                       // w may be gone as soon as it is awake
        PatternWaiter& p = *static_cast<PatternWaiter*>(w);
        if (holds(f->bits, p.pattern, p.mode)) {
            p.seen = f->bits;
            f->bits = after(f->bits, p.pattern, p.mode);
            f->waiters.remove(p);
            wake(p);
        }
        w = next;
    }
    return 0;
}
int32_t sceKernelClearEventFlag(uint64_t flag, uint64_t keep) {
    const std::shared_ptr<Flag> f = flags().find(flag);
    if (!f) return kernel_error(kESRCH);
    std::lock_guard lock(f->guard);
    f->bits &= keep;
    return 0;
}

int32_t sceKernelCancelEventFlag(uint64_t flag, uint64_t bits, int32_t* waiting) {
    const std::shared_ptr<Flag> f = flags().find(flag);
    if (!f) return kernel_error(kESRCH);
    std::lock_guard lock(f->guard);
    f->bits = bits;
    int32_t n = 0;
    for (const Waiter* w = f->waiters.front(); w; w = w->next) ++n;
    if (waiting) *waiting = n;
    end_waits(*f, kECANCELED);
    return 0;
}
int32_t sceKernelDeleteEventFlag(uint64_t flag) {
    const std::shared_ptr<Flag> f = flags().take(flag);
    if (!f) return kernel_error(kESRCH);
    std::lock_guard lock(f->guard);
    f->deleted = true;                                                      // for those that opened it by its name
    end_waits(*f, kEACCES);
    return 0;
}

int32_t sceKernelOpenEventFlag(uint64_t* flag, const char* name) {
    std::string wanted;
    if (!flag) return kernel_error(kEINVAL);
    if (const int32_t error = copy_name(name, wanted)) return kernel_error(error);
    std::shared_ptr<Flag> f = flags().find_shared(wanted);
    return sce(f ? give_handle(flag, std::move(f)) : kENOENT);
}
int32_t sceKernelCloseEventFlag(uint64_t flag) { return flags().take(flag) ? 0 : kernel_error(kESRCH); }

}  // namespace nue::legacy::ps4::system::sync
