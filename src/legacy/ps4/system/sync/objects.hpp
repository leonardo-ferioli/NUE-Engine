// What the kernel's semaphores and event flags have in common: handles, names, timeouts that tell how much of them is left, and a wait whose end is told by
// whoever ends it. Package ps4-kernel-sync.
#pragma once
#include "threads/deadline.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/core.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nue::legacy::ps4::system::sync {

// Attributes of both: the order in which waiting threads are served, and whether others find the object by its name.
inline constexpr uint32_t kInOrder = 1, kByPriority = 2, kOrders = 3, kShared = 0x100;

inline int32_t sce(int32_t errno_number) { return errno_number ? kernel_error(errno_number) : 0; }

// So long from now. The parts have been looked at (threads::valid).
inline int64_t deadline_after(const Timespec& t) {
    const int64_t now = nue_time_ns();
    return t.seconds > (kForever - now) / 1'000'000'000 - 1 ? kForever : now + t.seconds * 1'000'000'000 + t.nanoseconds;
}

// A name as the kernel keeps it, 31 characters at most. 0 or an errno.
inline int32_t copy_name(const char* name, std::string& out) {
    if (!name) return kEINVAL;
    size_t length = 0;
    while (length < 32 && name[length]) ++length;
    if (length == 32) return kENAMETOOLONG;
    out.assign(name, length);
    return 0;
}

// The numbers that titles hold for objects of one kind. A number is not used again until 32768 others of its place have been, so a call with the handle of
// something that is gone says so. T has `name` and `attributes`, which do not change, and `deleted`, an atomic flag.
template <class T> class Handles {
public:
    uint64_t add(std::shared_ptr<T> object) {                               // 0: there are too many
        std::unique_lock lock(mutex_);
        uint32_t place = uint32_t(places_.size());
        if (place < kMost) places_.emplace_back();
        else if (!free_.empty()) { place = free_.front(); free_.pop_front(); }
        else return 0;
        Place& p = places_[place];
        p.object = std::move(object);
        return uint64_t(p.life) << 16 | (place + 1);
    }
    std::shared_ptr<T> find(uint64_t handle) const {                        // null: no such object
        std::shared_lock lock(mutex_);
        const Place* const p = at(handle);
        return p ? p->object : nullptr;
    }
    std::shared_ptr<T> take(uint64_t handle) {                              // the handle is nobody's from here on
        std::unique_lock lock(mutex_);
        Place* const p = const_cast<Place*>(at(handle));
        if (!p) return nullptr;
        std::shared_ptr<T> object = std::move(p->object);
        p->object = nullptr;
        p->life = (p->life + 1) & 0x7FFF;
        free_.push_back(uint32_t(p - places_.data()));
        return object;
    }
    std::shared_ptr<T> find_shared(std::string_view name) const {
        std::shared_lock lock(mutex_);
        for (const Place& p : places_) {
            if (p.object && (p.object->attributes & kShared) && !p.object->deleted && p.object->name == name) return p.object;
        }
        return nullptr;
    }
private:
    struct Place { std::shared_ptr<T> object; uint32_t life = 0; };
    static constexpr uint32_t kMost = 0xFFFF;
    const Place* at(uint64_t handle) const {
        const uint64_t place = (handle & 0xFFFF) - 1;                       // of a handle that ends in 0: beyond every place
        if (place >= places_.size() || handle >> 16 != places_[place].life || !places_[place].object) return nullptr;
        return &places_[place];
    }
    mutable std::shared_mutex mutex_;
    std::vector<Place> places_;
    std::deque<uint32_t> free_;
};

// A timeout in microseconds, in a variable of the title's that gets back what was left of it. No variable: for ever.
class TimeLeft {
public:
    explicit TimeLeft(uint32_t* variable)
        : variable_(variable), none_(variable && !*variable), deadline_(variable ? threads::deadline_in(*variable) : kForever) {}
    bool none() const { return none_; }                                     // it does not want to wait at all
    int64_t deadline() const { return deadline_; }
    void tell(int32_t error) const {
        if (!variable_) return;
        const int64_t left = error == kETIMEDOUT ? 0 : (deadline_ - nue_time_ns()) / 1000;
        *variable_ = left > 0 ? uint32_t(left) : 0;
    }
private:
    uint32_t* const variable_;
    const bool none_;
    const int64_t deadline_;
};

struct ToldWaiter : Waiter {
    using Waiter::Waiter;
    int32_t error = 0;                                                      // how the wait ended, from whoever took it out of the queue
};
// `w` is in the queue already. 0 or an errno.
inline int32_t wait_until_told(std::mutex& guard, WaitQueue& queue, ToldWaiter& w, int64_t deadline) {
    LeaveQueue leave(guard, queue, w);
    for (;;) {
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) return w.error;
        if (how == Parked::TimedOut) return leave.now() ? kETIMEDOUT : w.error;
        checkpoint(*w.thread);
    }
}
inline uint32_t tell_all(WaitQueue& queue, int32_t error) {                 // with the object's lock. How many there were
    uint32_t n = 0;
    for (; Waiter* const w = queue.front(); ++n) {
        static_cast<ToldWaiter*>(w)->error = error;
        wake_first(queue);
    }
    return n;
}

}  // namespace nue::legacy::ps4::system::sync
