// How a thread of the title waits for another one. An object that threads wait for has a lock of its own (std::mutex) and a WaitQueue. Who waits puts a Waiter
// from its own stack in the queue, lets the lock go and parks; who wakes takes a Waiter out and calls wake(), all under the object's lock, because the Waiter
// may be gone right after.
//
//   Pthread& t = self();
//   Waiter w(t);
//   { std::lock_guard lock(o.guard); if (o.take()) return 0; o.waiters.push(w); }
//   LeaveQueue leave(o.guard, o.waiters, w);                   takes it out again on every way out, exceptions too
//   for (;;) {
//       const Parked how = park(w, deadline);
//       if (how == Parked::Woken) return 0;                    the other side took it out of the queue, and with it gave it what it waited for
//       if (how == Parked::TimedOut) return leave.now() ? kETIMEDOUT : 0;           false: it was woken at the last moment
//       checkpoint(t);                                         Interrupted: still in the queue, nothing is lost while a handler runs
//   }
#pragma once
#include "threads/pthread.hpp"

#include <cstdint>
#include <mutex>

namespace nue::legacy::ps4::system {

inline constexpr int64_t kForever = INT64_MAX;

struct Waiter {
    explicit Waiter(Pthread& waiting) : thread(&waiting), priority(waiting.priority) {}
    Waiter(const Waiter&) = delete;
    Waiter& operator=(const Waiter&) = delete;
    Pthread* thread;
    int32_t priority;                    // when it began to wait
    bool queued = false;                 // under the lock of the object
    bool woken = false;                  // under thread->parking
    Waiter* previous = nullptr;
    Waiter* next = nullptr;
};

class WaitQueue {
public:
    bool empty() const { return !first_; }
    Waiter* front() const { return first_; }
    void push(Waiter& w) { insert(w, nullptr); }                          // behind everybody
    void push_by_priority(Waiter& w) {                                    // behind those that go before it or came earlier with the same priority
        Waiter* before = first_;
        while (before && before->priority <= w.priority) before = before->next;
        insert(w, before);
    }
    void remove(Waiter& w) {
        (w.previous ? w.previous->next : first_) = w.next;
        (w.next ? w.next->previous : last_) = w.previous;
        w.previous = w.next = nullptr;
        w.queued = false;
    }
private:
    void insert(Waiter& w, Waiter* before) {                              // null: at the end
        w.next = before;
        w.previous = before ? before->previous : last_;
        (w.previous ? w.previous->next : first_) = &w;
        (before ? before->previous : last_) = &w;
        w.queued = true;
    }
    Waiter* first_ = nullptr;
    Waiter* last_ = nullptr;
};

enum class Parked { Woken, Interrupted, TimedOut };
// Sleeps until wake() of this waiter, interrupt() of its thread or the deadline (nue_time_ns). Once woken it stays so. A suspended thread does not come back
// before it is resumed.
Parked park(Waiter& waiter, int64_t deadline = kForever);
void wake(Waiter& waiter);               // take it out of its queue first, and hold the object's lock

inline bool wake_first(WaitQueue& queue) {
    Waiter* const w = queue.front();
    if (!w) return false;
    queue.remove(*w);
    wake(*w);
    return true;
}
inline void wake_all(WaitQueue& queue) { while (wake_first(queue)) {} }

class LeaveQueue {
public:
    LeaveQueue(std::mutex& guard, WaitQueue& queue, Waiter& waiter) : guard_(guard), queue_(queue), waiter_(waiter) {}
    ~LeaveQueue() { now(); }
    LeaveQueue(const LeaveQueue&) = delete;
    LeaveQueue& operator=(const LeaveQueue&) = delete;
    bool now() {                         // true: it was still waiting
        std::lock_guard lock(guard_);
        if (!waiter_.queued) return false;
        queue_.remove(waiter_);
        return true;
    }
private:
    std::mutex& guard_;
    WaitQueue& queue_;
    Waiter& waiter_;
};

}  // namespace nue::legacy::ps4::system
