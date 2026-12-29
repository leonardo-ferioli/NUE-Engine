// Who is reading the title's memory from outside its code. A reader takes no lock: the renderer holds memory thousands of times in a picture.
//
// Whoever takes memory away first writes that where a reader looks (the table of pages, Window::moving_) and then looks here; a reader first writes itself in here and then
// looks there. With a full fence between the two steps on both sides, at least one of them sees the other: the reader gives up, or the taker waits.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace nue::legacy::ps4::memory {

class Holds {
public:
    struct Slot { std::atomic<uint64_t> by{0}, first{0}, end{0}; };

    Holds() = default;
    ~Holds();
    Holds(const Holds&) = delete;
    Holds& operator=(const Holds&) = delete;

    Slot& enter(uint64_t first, uint64_t end);                          // ends with the fence
    void leave(Slot& slot);
    bool mine(uint64_t first, uint64_t end) const;                      // this thread is reading there
    bool others(uint64_t first, uint64_t end) const;                    // another one is. The caller has had its fence
    static int depth();                                                 // how many holds of this thread are inside each other now, in all windows

    using Clock = std::chrono::steady_clock;
    void wait(uint64_t first, uint64_t end);                            // until no other thread reads there
    void wait_until(uint64_t first, uint64_t end, Clock::time_point limit);

private:
    static constexpr unsigned kSlots = 64;
    struct Block { Slot slots[kSlots]; std::atomic<Block*> next{nullptr}; };       // another one is added when all are in use at once, and stays
    template <typename F> bool any(uint64_t first, uint64_t end, F&& who) const;

    Block head_;
    std::atomic<int> waiting_{0};
    std::mutex mutex_;                                                  // only for those who wait, and for whoever wakes them
    std::condition_variable left_;
};

struct Holding {
    Holds& holds;
    Holds::Slot& slot;
    Holding(Holds& h, uint64_t first, uint64_t end) : holds(h), slot(h.enter(first, end)) {}
    ~Holding() { holds.leave(slot); }
    Holding(const Holding&) = delete;
    Holding& operator=(const Holding&) = delete;
};

}  // namespace nue::legacy::ps4::memory
