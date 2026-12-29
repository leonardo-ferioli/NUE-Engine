// What pthread_mutex_t and ScePthreadMutex point to, for mutex.cpp and for the condition variables, which let a mutex go and take it back.
#pragma once
#include "threads/wait_queue.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace nue::legacy::ps4::system::threads {

enum MutexType : int32_t { kErrorCheck = 1, kRecursive = 2, kNormal = 3, kAdaptive = 4 };
enum MutexProtocol : int32_t { kProtocolNone = 0, kProtocolInherit = 1, kProtocolProtect = 2 };
// What a variable says that has no object behind it.
inline constexpr uint64_t kMutexDefault = 0, kMutexAdaptive = 1, kMutexDestroyed = 2;

struct MutexAttributes {
    int32_t type = kErrorCheck, protocol = kProtocolNone, ceiling = 0, gen = 0;
    void renew() { *this = MutexAttributes{}; }
};
MutexAttributes* mutex_attributes_of(const uint64_t* variable);

struct Mutex {
    static constexpr uint32_t kAwaited = 1;
    std::atomic<uint32_t> state{0};                         // the number of the owner << 1, and kAwaited when somebody is in the queue; 0: free
    uint32_t again = 0;                                     // how many times more than once its owner has locked it (kRecursive)
    int32_t type = kErrorCheck, protocol = kProtocolNone, ceiling = 0;
    std::atomic<int32_t> spin_loops{0}, yield_loops{0};     // what a thread does before it sleeps
    std::mutex guard;                                       // for the queue, and for setting kAwaited
    WaitQueue waiters;
    std::string name;

    void renew();
    uint32_t owner() const { return state.load(std::memory_order_relaxed) >> 1; }
};

// The object of the title's variable, made here if a static initialiser is all there is. Null: destroyed.
Mutex* mutex_of(uint64_t* variable);
int32_t lock_mutex(Pthread& t, Mutex& m, int64_t deadline = kForever);
// Only for the owner: free, whatever the count, and as it was.
uint32_t let_go(Mutex& m);
void take_back(Pthread& t, Mutex& m, uint32_t again);

}  // namespace nue::legacy::ps4::system::threads
