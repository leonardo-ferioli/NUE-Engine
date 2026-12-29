// What a sem_t of the title points to, for posix_semaphore.cpp and for the ones with names.
#pragma once
#include "threads/stable.hpp"
#include "threads/wait_queue.hpp"

#include <cstdint>
#include <mutex>
#include <string>

namespace nue::legacy::ps4::system::sync {

inline constexpr uint32_t kMostUnits = 0x7FFFFFFF;                          // SEM_VALUE_MAX

struct PosixSemaphore {
    std::mutex guard;
    WaitQueue waiters;
    uint32_t units = 0;                                                     // 0 while anybody waits: a unit goes straight to the first in the queue
    bool named = false;
    std::string name;
    void renew() { units = 0; named = false; name.clear(); }
};

// Points `variable` to a new one. 0 or an errno.
int32_t make_semaphore(uint64_t* variable, uint32_t units, const char* name, bool named = false);
void end_semaphore(uint64_t* variable);

}  // namespace nue::legacy::ps4::system::sync
