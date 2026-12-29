// Event queues: FreeBSD's kqueue with the console's own kinds of event, behind sceKernelCreateEqueue and behind kqueue. A queue holds what it was asked to look
// out for, at most one event for each number and filter. Something that happens twice before anybody waits is one event; those that count say how often in
// `data`.
//
//   level   (the default)  the event is there for as long as its cause is: a file with bytes left, a user event until it is deleted
//   edge    (kEventClear)  whoever gets it takes it away; timers, flips and the graphics processor are always like this
//
// Timers take no thread: every wait knows when the next one is due. Descriptors that answer by themselves are asked every two milliseconds while somebody
// waits.
#pragma once
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::ps4::system::sync {

inline constexpr int16_t kFilterFile = -4;                                  // EVFILT_VNODE
// `flags`, beside the ones of services.hpp: EV_ENABLE, EV_DISABLE, EV_RECEIPT, EV_DISPATCH, those that only the queue sets, EV_ERROR and EV_EOF.
inline constexpr uint16_t kEventEnable = 4, kEventDisable = 8, kEventReceipt = 0x40, kEventDispatch = 0x80;
inline constexpr uint16_t kEventSystem = 0xF000, kEventError = 0x4000, kEventEnd = 0x8000;
// `fflags` of a change to a user event: the first says that it happens, two bits what the 24 lower ones are for.
enum UserNote : uint32_t {
    kNoteTrigger = 0x01000000, kNoteAnd = 0x40000000, kNoteOr = 0x80000000, kNoteCopy = 0xC0000000, kNoteHow = 0xC0000000, kNoteBits = 0x00FFFFFF,
};

class EventQueue {
public:
    explicit EventQueue(std::string name) : name_(std::move(name)) {}

    // One change as kevent takes it. 0 or an errno: kENOENT, there is no such event and the change does not add it.
    int32_t change(const KernelEvent& c);
    // Something has happened. Any thread. False: this queue does not look out for it.
    bool trigger(uint64_t ident, int16_t filter, uint32_t fflags, uint64_t data);
    // Up to `room` events, the ones that happened first first. How many; 0: the deadline has passed; -kEBADF: the queue is no more.
    int32_t wait(KernelEvent* out, int32_t room, int64_t deadline) { return wait_for(out, room, deadline); }
    int32_t wait_ready(int64_t deadline) { return wait_for(nullptr, 0, deadline); }     // the same, and takes nothing. 1: there is something
    void close();                                                           // whoever waits is told
    const std::string& name() const { return name_; }

private:
    struct Event {
        uint64_t ident = 0;
        int16_t filter = 0;
        uint16_t flags = 0;
        uint64_t user = 0;
        uint32_t asked = 0;                                                 // `fflags` and `data` as the title gave them
        uint64_t asked_data = 0;
        uint32_t fflags = 0;                                                // and as it gets them: what has happened
        uint64_t data = 0;
        bool holds = false;                                                 // its cause is there
        bool active = false, queued = false, disabled = false;
        bool ended = false;                                                 // of a descriptor
        const void* object = nullptr;
        int64_t next = kForever, period = 0;                                // of a timer, in ns
    };
    int32_t wait_for(KernelEvent* out, int32_t room, int64_t deadline);
    bool look_at_descriptors();                                             // without the lock. True: there are some
    // ---- with the lock
    Event* find(uint64_t ident, int16_t filter);
    void activate(Event& e);
    void drop(Event& e);
    void set_timer(Event& e);
    void run_timers(int64_t now);
    int64_t next_timer() const;
    int32_t collect(KernelEvent* out, int32_t room);
    bool any_ready() const;

    const std::string name_;
    std::mutex guard_;
    WaitQueue waiters_;
    std::vector<std::unique_ptr<Event>> events_;
    std::vector<Event*> ready_;                                             // in the order they became so
    uint32_t descriptors_ = 0;                                              // how many events are about descriptors that have to be asked
    bool closed_ = false;
};

bool is_filter(int16_t filter);

// ---- the queues of the process, by the number that is also a descriptor (so close, poll and select know them)
int32_t add_queue(std::string name);                                        // the number, or minus an errno
std::shared_ptr<EventQueue> find_queue(uint64_t number);
bool remove_queue(uint64_t number);
void trigger_event(uint64_t ident, int16_t filter, uint32_t fflags, uint64_t data);        // in every queue

}  // namespace nue::legacy::ps4::system::sync
