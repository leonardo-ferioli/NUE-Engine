#include "memory/holds.hpp"

namespace nue::legacy::ps4::memory {
namespace {

struct ThisThread { unsigned next = 0; int depth = 0; };
thread_local ThisThread t_this;
uint64_t me() { return reinterpret_cast<uint64_t>(&t_this); }           // `use` runs no code of the title, so no fiber goes on in another thread in between

}  // namespace

Holds::~Holds() {
    for (Block* b = head_.next.load(std::memory_order_relaxed); b;) { Block* next = b->next.load(std::memory_order_relaxed); delete b; b = next; }
}

int Holds::depth() { return t_this.depth; }

Holds::Slot& Holds::enter(uint64_t first, uint64_t end) {
    ThisThread& t = t_this;
    const uint64_t id = me();
    for (Block* b = &head_;;) {
        for (unsigned i = 0; i < kSlots; ++i) {
            const unsigned n = (t.next + i) % kSlots;                   // where this thread was last: usually free, and in its cache
            Slot& s = b->slots[n];
            uint64_t nobody = 0;
            if (s.by.load(std::memory_order_relaxed) || !s.by.compare_exchange_strong(nobody, id, std::memory_order_acquire, std::memory_order_relaxed)) continue;
            s.first.store(first, std::memory_order_relaxed);
            s.end.store(end, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_seq_cst);
            t.next = n;
            ++t.depth;
            return s;
        }
        Block* next = b->next.load(std::memory_order_acquire);
        if (!next) {
            Block* fresh = new Block;
            if (b->next.compare_exchange_strong(next, fresh, std::memory_order_acq_rel, std::memory_order_acquire)) next = fresh;
            else delete fresh;
        }
        b = next;
    }
}

void Holds::leave(Slot& s) {
    --t_this.depth;
    s.end.store(0, std::memory_order_release);                          // what was read was read before this
    s.by.store(0, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (!waiting_.load(std::memory_order_relaxed)) return;
    { std::lock_guard lock(mutex_); }                                   // whoever saw the slot still in use is asleep by now, and not on its way there
    left_.notify_all();
}

template <typename F> bool Holds::any(uint64_t first, uint64_t end, F&& who) const {
    for (const Block* b = &head_; b; b = b->next.load(std::memory_order_acquire)) {
        for (const Slot& s : b->slots) {
            const uint64_t by = s.by.load(std::memory_order_acquire);
            if (by && who(by) && s.first.load(std::memory_order_acquire) < end && s.end.load(std::memory_order_acquire) > first) return true;
        }
    }
    return false;
}
bool Holds::mine(uint64_t first, uint64_t end) const { return t_this.depth && any(first, end, [id = me()](uint64_t by) { return by == id; }); }
bool Holds::others(uint64_t first, uint64_t end) const { return any(first, end, [id = me()](uint64_t by) { return by != id; }); }

void Holds::wait(uint64_t first, uint64_t end) {
    waiting_.fetch_add(1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    {
        std::unique_lock lock(mutex_);
        left_.wait(lock, [&] { return !others(first, end); });
    }
    waiting_.fetch_sub(1, std::memory_order_relaxed);
}
void Holds::wait_until(uint64_t first, uint64_t end, Clock::time_point limit) {
    waiting_.fetch_add(1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    {
        std::unique_lock lock(mutex_);
        left_.wait_until(lock, limit, [&] { return !others(first, end); });
    }
    waiting_.fetch_sub(1, std::memory_order_relaxed);
}

}  // namespace nue::legacy::ps4::memory
