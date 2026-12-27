// Package xbox-ke writes this class. What is here so far lets the other parts of the kernel be linked and tested: everything that does not have to wait. A wait that has
// to, a timer, an APC and a completion port stop with their name.
#include "kernel.hpp"

#include <utility>

namespace nue::legacy::xbox::system {
namespace {
[[noreturn]] void missing(const char* what) { throw x86::GuestFault(0, std::string("Dispatcher: ") + what + " is not written yet"); }
}  // namespace

struct Dispatcher::Impl {};
Dispatcher::Dispatcher(Kernel& kernel) : kernel_(kernel), impl_(std::make_unique<Impl>()) {}
Dispatcher::~Dispatcher() = default;

uint64_t Dispatcher::deadline(const int64_t* timeout) const {
    if (!timeout) return kForever;
    const uint64_t now = kernel_.bridge.clock().now();
    if (*timeout <= 0) return now + uint64_t(-*timeout) * 100;
    const uint64_t system = kernel_.system_time();
    return uint64_t(*timeout) <= system ? now : now + (uint64_t(*timeout) - system) * 100;
}

NtStatus Dispatcher::wait(std::span<const uint32_t> objects, bool all, bool, const int64_t* timeout) {
    const uint32_t self = kernel_.processor().current().kthread;
    const auto ready = [&](uint32_t object) {
        const DispatcherHeader& h = *kernel_.ptr<DispatcherHeader>(object);
        return h.SignalState > 0 || (h.Type == kMutantObject && kernel_.ptr<KMutant>(object)->OwnerThread == self);
    };
    const auto take = [&](uint32_t object) {
        DispatcherHeader& h = *kernel_.ptr<DispatcherHeader>(object);
        if (h.Type == kSynchronizationEvent || h.Type == kSynchronizationTimer) h.SignalState = 0;
        else if (h.Type == kSemaphoreObject) --h.SignalState;
        else if (h.Type == kMutantObject && --h.SignalState == 0) kernel_.ptr<KMutant>(object)->OwnerThread = self;
    };
    size_t free = 0;
    for (size_t n = 0; n < objects.size(); ++n) {
        if (!ready(objects[n])) continue;
        ++free;
        if (!all) { take(objects[n]); return NtStatus(n); }
    }
    if (all && free == objects.size()) { for (const uint32_t o : objects) take(o); return kStatusSuccess; }
    if (timeout && *timeout == 0) return kStatusTimeout;
    missing("a wait for something that is not there yet");
}
NtStatus Dispatcher::delay(bool, const int64_t* timeout) { kernel_.processor().block(deadline(timeout)); return kStatusSuccess; }

void Dispatcher::signaled(uint32_t) {}                              // nobody can be waiting
int32_t Dispatcher::set_event(uint32_t event) { return std::exchange(kernel_.ptr<KEvent>(event)->Header.SignalState, 1); }
int32_t Dispatcher::reset_event(uint32_t event) { return std::exchange(kernel_.ptr<KEvent>(event)->Header.SignalState, 0); }
int32_t Dispatcher::pulse_event(uint32_t event) { return reset_event(event); }

NtStatus Dispatcher::release_mutant(uint32_t mutant, bool abandoned, int32_t* previous) {
    KMutant& m = *kernel_.ptr<KMutant>(mutant);
    if (!abandoned && m.OwnerThread != kernel_.processor().current().kthread) return kStatusMutantNotOwned;
    if (previous) *previous = m.Header.SignalState;
    m.Header.SignalState = abandoned ? 1 : m.Header.SignalState + 1;
    m.Abandoned = abandoned;
    if (m.Header.SignalState == 1) m.OwnerThread = 0;
    return kStatusSuccess;
}
NtStatus Dispatcher::release_semaphore(uint32_t semaphore, int32_t count, int32_t* previous) {
    KSemaphore& s = *kernel_.ptr<KSemaphore>(semaphore);
    if (count <= 0 || int64_t(s.Header.SignalState) + count > s.Limit) return kStatusSemaphoreLimit;
    if (previous) *previous = s.Header.SignalState;
    s.Header.SignalState += count;
    return kStatusSuccess;
}

bool Dispatcher::set_timer(uint32_t, int64_t, int32_t, uint32_t) { missing("a timer"); }
bool Dispatcher::cancel_timer(uint32_t) { return false; }
void Dispatcher::queue_apc(Thread&, uint32_t, uint32_t, uint32_t, uint32_t) { missing("an APC"); }
bool Dispatcher::run_apcs() { return false; }
void Dispatcher::alert(Thread&) { missing("alerting a thread"); }
void Dispatcher::post_completion(uint32_t, uint32_t, uint32_t, NtStatus, uint32_t) { missing("a completion port"); }
void Dispatcher::thread_ended(Thread&) {}

}  // namespace nue::legacy::xbox::system
