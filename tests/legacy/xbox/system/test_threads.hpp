// For the tests of waits, timers and threads: routines of the test run as threads of the title, call the kernel through its export table, and write down in which order things
// happen. The clock is stepped, so an order and a time are exact: waiting takes no steps, and only safe points and KeStallExecutionProcessor let time pass.
#pragma once
#include "test_core.hpp"
#include "ke/ke.hpp"

#include <string>

namespace threads_test {
using namespace core_test;
using namespace nue::legacy::xbox::system::ke;

inline std::string t_trace;

inline Running& c() { return static_cast<Running&>(*t_console); }
inline Kernel& k() { return c().k; }
inline Processor& cpu() { return c().bridge.processor(); }
inline uint64_t now() { return c().clock.now(); }
inline uint32_t call(X86Context& ctx, std::string_view name, std::initializer_list<uint32_t> arguments = {}) { return c().call(ctx, name, arguments); }

// A thread with a priority of its own, which runs when the processor gets to it.
template <auto Function> Thread& start(uint32_t context = 0, int priority = 8) {
    return *cpu().create({.start_routine = c().routine<Function>(), .start_context = context, .priority = priority});
}
// The address of a time limit: relative, in microseconds.
inline uint32_t in_us(uint64_t microseconds) {
    const uint32_t at = c().memory(8);
    *k().ptr<int64_t>(at) = -int64_t(microseconds) * 10;
    return at;
}
inline uint32_t date(uint64_t value) {
    const uint32_t at = c().memory(8);
    *k().ptr<uint64_t>(at) = value;
    return at;
}
// KeWaitForSingleObject(object, Executive, KernelMode, not alertable, limit)
inline uint32_t wait_for(X86Context& ctx, uint32_t object, uint32_t limit = 0) { return call(ctx, "KeWaitForSingleObject", {object, 0, 0, 0, limit}); }
inline void sleep_us(X86Context& ctx, uint64_t microseconds) { CHECK_EQ(call(ctx, "KeDelayExecutionThread", {0, 0, in_us(microseconds)}), 0u); }
inline uint32_t self() { return cpu().current().kthread; }
inline KThread& block(uint32_t kthread) { return *k().ptr<KThread>(kthread); }
inline void turn() { cpu().yield(); t_trace += '.'; }                               // the others of this priority run until they wait or give way
inline int32_t state(uint32_t object) { return k().ptr<DispatcherHeader>(object)->SignalState; }
inline uint32_t event(X86Context& ctx, uint32_t type, bool set = false) {
    const uint32_t at = c().memory(sizeof(KEvent));
    call(ctx, "KeInitializeEvent", {at, type, set ? 1u : 0u});
    return at;
}
inline uint32_t semaphore(X86Context& ctx, uint32_t count, uint32_t limit) {
    const uint32_t at = c().memory(sizeof(KSemaphore));
    call(ctx, "KeInitializeSemaphore", {at, count, limit});
    return at;
}
inline uint32_t mutant(X86Context& ctx, bool owned) {
    const uint32_t at = c().memory(sizeof(KMutant));
    call(ctx, "KeInitializeMutant", {at, owned ? 1u : 0u});
    return at;
}

// Runs a routine as the title's first thread and says what was written down.
template <auto Function> int stage() {
    t_trace.clear();
    Running console;
    return console.run<Function>();
}
inline bool traced(const char* expected) {
    if (t_trace == expected) return true;
    std::printf("  it was \"%s\"\n  and not \"%s\"\n", t_trace.c_str(), expected);
    return false;
}

}  // namespace threads_test
