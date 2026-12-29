// A thread from its first moment to its last, for the files of this folder: which Pthreads exist, how one ends.
#pragma once
#include "threads/pthread.hpp"

#include <vector>

namespace nue::legacy::ps4::system::threads {

Pthread& new_pthread();                                     // with one reference, and not known yet
void announce(Pthread& t);                                  // from now on from_handle finds it
void forget(Pthread& t);                                    // the opposite: it is over, and nobody may ask about it any more. Its mutex may be held
void release(Pthread& t);                                   // one reference less; with the last one the memory is free for another thread
std::vector<Pthread*> everybody();                          // the threads that exist and have not been waited for
uint32_t main_thread_id();                                  // of the title's first thread; 0: it has not called anything of this folder yet

// The bridge's thread has begun (`thread` is complete), or it has run its last guest code.
void has_begun(Pthread& t, Thread& thread);
void has_ended(Pthread& t, uint64_t result);

// What a thread does for the title when it ends: cleanup handlers, the destructors of thread-local objects, those of its keys. In guest code, on the ending
// thread.
void last_duties(X64Context& c, Pthread& t);
[[noreturn]] void leave(X64Context& c, Pthread& t, uint64_t result);        // pthread_exit, from any depth
inline constexpr uint64_t kCanceled = 1;                    // PTHREAD_CANCELED: what joining a cancelled thread gives

void run_key_destructors(X64Context& c, Pthread& t);        // keys.cpp
void run_thread_destructors(X64Context& c);                 // thread_atexit.cpp

int32_t suspend(Pthread& t);                                // suspend.cpp. Returns when it is at rest, or after a moment
void resume(Pthread& t);

}  // namespace nue::legacy::ps4::system::threads
