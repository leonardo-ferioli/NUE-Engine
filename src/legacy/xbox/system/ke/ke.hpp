// For the files of this folder: what they share, and the list of them. Each add_... provides the exports of one file.
#pragma once
#include "ex/lists.hpp"
#include "kernel.hpp"

#include <string>
#include <utility>

namespace nue::legacy::xbox::system::ke {

// Of KDpc, KApc and the device queue, which begin with a type like the dispatcher's objects.
enum : int16_t { kApcObject = 18, kDpcObject = 19, kDeviceQueueObject = 20 };
enum : NtStatus {
    kStatusTimerResumeIgnored = 0x40000025, kStatusNoYieldPerformed = 0x40000024, kStatusMutantLimitExceeded = NtStatus(0xC0000191),
};
inline constexpr uint32_t kMostWaitObjects = 64;
inline constexpr uint8_t kDpcLevel = kDispatchLevel, kSynchLevel = 28;

inline WaitMode mode_of(uint8_t processor_mode) { return processor_mode ? WaitMode::User : WaitMode::Kernel; }

// The title may name an object by the second view of RAM (0xF0000000). There is one object, so who waits for it is found by one address.
inline uint32_t plain(uint32_t address) { return address - kWriteCombined < kWriteCombinedSize ? address - kWriteCombined + kRamBegin : address; }

inline void fill_header(Kernel& k, uint32_t address, uint8_t type, uint32_t bytes, int32_t state) {
    const uint32_t list = address + uint32_t(offsetof(DispatcherHeader, WaitListHead));
    *k.ptr<DispatcherHeader>(address) = {type, 0, uint8_t(bytes / 4), 0, state, {list, list}};
}
void fill_timer(Kernel& k, uint32_t timer, uint32_t type);          // timer_calls.cpp: 0 notification, 1 synchronization
void fill_apc(Kernel& k, uint32_t apc, uint32_t kthread, uint32_t kernel_routine, uint32_t rundown_routine, uint32_t normal_routine, uint8_t mode, uint32_t context);    // apc_calls.cpp
void fill_queue(Kernel& k, uint32_t queue, uint32_t threads);       // queue_calls.cpp

// An object by its handle, held while a call works with it: a wait goes on when another thread closes the handle.
class Held {
public:
    Held(Kernel& k, uint32_t handle, ObjectType type) : kernel_(k), status(k.objects.find(handle, type, body)) {
        if (status == kStatusSuccess) k.objects.reference(body); else body = 0;
    }
    ~Held() { if (body) kernel_.objects.dereference(body); }
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
private:
    Kernel& kernel_;
public:
    uint32_t body = 0;
    NtStatus status;
};

// NtCreate...: a new object, filled by `fill(address)`, under the name in the attributes if they have one.
template <class Fill> NtStatus make_object(Kernel& k, ObjectType type, uint32_t bytes, Guest<ObjectAttributes> attributes, Guest<uint32_t> handle, const Fill& fill) {
    uint32_t body = k.objects.create(type, bytes);
    if (!body) return kStatusInsufficientResources;
    fill(body);
    uint32_t h = 0;
    const NtStatus status = k.objects.insert(body, k.ptr(attributes), h);
    if (status >= 0) *k.ptr(handle) = h;
    return status;
}

// The end of a call that gave something to others: the first of the ready threads runs. Unless the title says that a wait follows at once: then the IRQL stays at 2 until that
// wait has begun, so that the two are one step.
inline void after_signal(Kernel& k, uint8_t wait_follows) {
    Processor& p = k.processor();
    if (!wait_follows) return p.reschedule();
    KThread& self = *k.ptr<KThread>(p.current().kthread);
    self.WaitNext = 1;
    self.WaitIrql = p.irql();
    if (p.irql() < kDpcLevel) p.raise_irql(kDpcLevel);
}
// What was held back runs now, if the IRQL lets it.
inline void look(Kernel& k) { k.processor().lower_irql(k.processor().irql()); }

void timers_of_ended_thread(Kernel& k, uint32_t kthread);           // timer_objects.cpp: their APCs have nobody to run them any more

void add_interlocked(Exports& e);
void add_waits(Exports& e);
void add_events(Exports& e);
void add_mutants(Kernel& k);
void add_semaphores(Exports& e);
void add_timers(Exports& e);
void add_timer_objects(Kernel& k);
void add_apcs(Exports& e);
void add_queues(Exports& e);
void add_completion_ports(Kernel& k);
void add_device_queues(Exports& e);
void add_levels(Exports& e);
void add_interrupts(Exports& e);
void add_thread_calls(Exports& e);
void add_time_calls(Exports& e);
void add_float_state(Exports& e);

}  // namespace nue::legacy::xbox::system::ke
