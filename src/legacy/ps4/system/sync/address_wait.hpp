// Threads that wait on an address of the title's memory: what FreeBSD's _umtx_op is made of. An address has no object. All addresses share 256 places, each
// with a lock and a queue, and a waiter says which address it is about and what for: the same one may be a word to one thread and a mutex to another.
#pragma once
#include "threads/wait_queue.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>

namespace nue::legacy::ps4::system::sync {

enum class At : uint8_t { Word, Lock, Mutex, Condition, Readers, Writers, Semaphore };

struct AddressWaiter : Waiter {
    AddressWaiter(Pthread& t, const void* a, At k) : Waiter(t), address(a), kind(k) {}
    const void* const address;
    const At kind;
};
struct AddressPlace {
    std::mutex guard;
    WaitQueue waiters;
};
AddressPlace& place_of(const void* address);
// ---- with the guard of the address's place
uint32_t waiting_at(const AddressPlace& place, const void* address, At kind);
uint32_t wake_at(AddressPlace& place, const void* address, At kind, uint32_t most);        // the ones that came first. How many

int32_t wait_in(AddressPlace& place, AddressWaiter& w, int64_t deadline);   // in the queue already. 0: woken, or kETIMEDOUT

// Sleeps at the address if `still` says so. It is asked under the guard, and whoever changes the word and wakes takes the guard too: nothing slips in between.
template <class Still> int32_t wait_at(const void* address, At kind, int64_t deadline, Still still) {
    AddressPlace& place = place_of(address);
    AddressWaiter w(self(), address, kind);
    {
        std::lock_guard lock(place.guard);
        if (!still()) return 0;
        place.waiters.push(w);
    }
    return wait_in(place, w, deadline);
}

// The title's words: its own code changes them with atomic instructions and no lock.
template <class T> std::atomic<T>& word_at(void* address) {
    static_assert(sizeof(std::atomic<T>) == sizeof(T) && std::atomic<T>::is_always_lock_free);
    return *static_cast<std::atomic<T>*>(address);
}

}  // namespace nue::legacy::ps4::system::sync
