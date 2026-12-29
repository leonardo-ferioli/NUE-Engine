// Objects behind a pointer in the title's memory: mutexes, conditions, attributes, threads.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>

namespace nue::legacy::ps4::system::threads {

// The title's variable holds the address of the object, or a small number: not made yet, destroyed. Titles look at it from several threads.
inline std::atomic<uint64_t>& shared(uint64_t* variable) {
    static_assert(sizeof(std::atomic<uint64_t>) == 8 && std::atomic<uint64_t>::is_always_lock_free);
    return *reinterpret_cast<std::atomic<uint64_t>*>(variable);
}

template <class T> T* object_at(uint64_t address) { return reinterpret_cast<T*>(static_cast<uintptr_t>(address)); }

// Memory of objects of one kind. It never goes back to the heap, and what is given back rests behind others before it is used again: a thread that still looks
// at an object which another one destroys (a mutex that is unlocked and freed at once, a handle of a thread that ends) finds an object, not somebody else's
// memory. T::renew() makes it new.
template <class T> class Stable {
public:
    T* take() {
        {
            std::lock_guard lock(mutex_);
            if (resting_.size() > kRest) {
                T* const old = resting_.front();
                resting_.pop_front();
                old->renew();
                return old;
            }
        }
        return new T;
    }
    void give(T* object) { std::lock_guard lock(mutex_); resting_.push_back(object); }
private:
    static constexpr size_t kRest = 64;
    std::mutex mutex_;
    std::deque<T*> resting_;
};
template <class T> Stable<T>& stable() { static auto* s = new Stable<T>; return *s; }

// The object of a variable that a title may have set up with a static initialiser: the first thread that uses it makes it, and of two that race one wins.
// `destroyed` and anything below it are the numbers that are no address; `make(object, number)` sets up a new one. Null: destroyed.
template <class T, class Make> T* object_of(uint64_t* variable, uint64_t destroyed, Make&& make) {
    std::atomic<uint64_t>& v = shared(variable);
    uint64_t seen = v.load(std::memory_order_acquire);
    if (seen > destroyed) return object_at<T>(seen);
    if (seen == destroyed) return nullptr;
    T* const made = stable<T>().take();
    make(*made, seen);
    if (v.compare_exchange_strong(seen, reinterpret_cast<uint64_t>(made), std::memory_order_acq_rel, std::memory_order_acquire)) return made;
    stable<T>().give(made);
    return seen > destroyed ? object_at<T>(seen) : nullptr;
}

}  // namespace nue::legacy::ps4::system::threads
