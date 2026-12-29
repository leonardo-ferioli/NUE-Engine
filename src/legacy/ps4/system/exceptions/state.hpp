// Who has blocked what, which signals wait for whom, and who handles them. One lock for all of it, never held while the title's code runs or while another lock of the layer is taken.
#pragma once
#include "exceptions/types.hpp"
#include "threads/pthread.hpp"

#include <cstdint>
#include <map>
#include <mutex>

namespace nue::legacy::ps4::system::exceptions {

struct Arrival { int32_t code = kByUser; uint64_t value = 0; };             // who sent it, and what sigqueue gave with it

struct ThreadSignals {
    uint32_t thread = 0;                                                    // Pthread::id: the object is used again for other threads
    SignalSet blocked, pending;
    SignalSet awaited;                                                      // sigwait: these do not go to a handler while it waits
    std::map<int32_t, Arrival> arrivals;                                    // of those pending
    SignalStack stack;                                                      // sigaltstack
    bool on_stack = false;
    uint64_t handled = 0;                                                   // how many handlers have begun, for sigsuspend
};

struct Handling { Action action; bool console = false; };                   // console: by sceKernelInstallExceptionHandler, whose handlers have another signature

struct State {
    std::mutex mutex;
    std::map<Pthread*, ThreadSignals> threads;
    Handling handlings[kSignals + 1];

    ThreadSignals& of(Pthread& t);                                          // under the mutex
};
State& state();

inline SignalSet without_the_two(SignalSet s) { s.remove(kSigKill); s.remove(kSigStop); return s; }        // nobody can block or handle SIGKILL and SIGSTOP

// deliver.cpp
void send(Pthread& t, int32_t signal, const Arrival& arrival);              // from any thread. To the running one: call deliver_pending after it
void deliver_pending(Pthread& t);                                           // runs the handlers of what waits for the running thread. Hold nothing; it may not return

}  // namespace nue::legacy::ps4::system::exceptions
