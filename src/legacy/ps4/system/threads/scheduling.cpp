// Priorities, policies and cores. The title's numbers are kept as they are and told back; the host gets the nearest it has (host_priority of the bridge, in
// four bands), and the cores only if the host program asks for that: a mask made for the console's seven cores is seldom right for another machine's.
#include "threads/functions.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"
#include "nue/power.h"

namespace nue::legacy::ps4::system::threads {
namespace {

struct Found { Pthread* thread; int32_t error; };
Found find(uint64_t handle) {
    if (!handle) return {nullptr, kEINVAL};
    Pthread* const t = from_handle(handle);
    return {t, t ? 0 : kESRCH};
}

}  // namespace

uint64_t cores_of(uint64_t mask) { return mask & ((uint64_t(1) << system_configuration().processors) - 1); }

void host_scheduling(Pthread& t) {
    if (!t.thread || !t.thread->host) return;               // a thread of the host that called in keeps what the host gave it
    nue_thread_set_priority(t.thread->host, host_priority(t.priority));
    if (system_configuration().forward_affinity) nue_thread_set_affinity(t.thread->host, t.affinity);
}

void pthread_yield() { checkpoint(self()); nue_thread_yield(); }
int32_t sched_yield() { pthread_yield(); return 0; }

// The largest number, which is the least important.
int32_t sched_get_priority_max(int32_t policy) { return policy == kFifo || policy == kRoundRobin ? kPriorityLowest : kEINVAL; }
int32_t sched_get_priority_min(int32_t policy) { return policy == kFifo || policy == kRoundRobin ? kPriorityHighest : kEINVAL; }

int32_t pthread_getprio(uint64_t thread, int32_t* priority) {
    if (!priority) return kEINVAL;
    const auto [t, error] = find(thread);
    if (error) return error;
    std::lock_guard lock(t->mutex);
    *priority = t->priority;
    return 0;
}
int32_t pthread_setprio(uint64_t thread, int32_t priority) {
    const auto [t, error] = find(thread);
    if (error) return error;
    std::lock_guard lock(t->mutex);
    if (!priority_fits(t->policy, priority)) return kEINVAL;
    t->priority = priority;
    host_scheduling(*t);
    return 0;
}
int32_t pthread_getschedparam(uint64_t thread, int32_t* policy, int32_t* priority) {
    if (!policy || !priority) return kEINVAL;
    const auto [t, error] = find(thread);
    if (error) return error;
    std::lock_guard lock(t->mutex);
    *policy = t->policy;
    *priority = t->priority;
    return 0;
}
int32_t pthread_setschedparam(uint64_t thread, int32_t policy, const int32_t* priority) {
    if (!priority) return kEINVAL;
    const auto [t, error] = find(thread);
    if (error) return error;
    if (policy < kFifo || policy > kRoundRobin || !priority_fits(policy, *priority)) return kEINVAL;
    std::lock_guard lock(t->mutex);
    t->policy = policy;
    t->priority = *priority;
    host_scheduling(*t);
    return 0;
}

int32_t getaffinity(uint64_t thread, uint64_t* mask) {
    if (!mask) return kEINVAL;
    const auto [t, error] = find(thread);
    if (error) return error;
    std::lock_guard lock(t->mutex);
    *mask = t->affinity;
    return 0;
}
int32_t setaffinity(uint64_t thread, uint64_t mask) {
    const auto [t, error] = find(thread);
    if (error) return error;
    if (!cores_of(mask)) return kEINVAL;
    std::lock_guard lock(t->mutex);
    t->affinity = cores_of(mask);
    host_scheduling(*t);
    return 0;
}
int32_t pthread_getaffinity_np(uint64_t thread, uint64_t bytes, CpuSet* set) {
    uint64_t mask = 0;
    if (!set || !bytes) return kEINVAL;
    if (const int32_t error = getaffinity(thread, &mask)) return error;
    write_cpu_set(set, bytes, mask);
    return 0;
}
int32_t pthread_setaffinity_np(uint64_t thread, uint64_t bytes, const CpuSet* set) {
    uint64_t mask = 0;
    if (!set || !read_cpu_set(set, bytes, mask)) return kEINVAL;
    return setaffinity(thread, mask);
}

// How many kernel threads the title's threads share: one each, whatever is said.
namespace { std::atomic<int32_t> g_concurrency{0}; }
int32_t pthread_getconcurrency() { return g_concurrency; }
int32_t pthread_setconcurrency(int32_t level) {
    if (level < 0) return kEINVAL;
    g_concurrency = level;
    return 0;
}
int32_t set_besteffort(uint64_t thread, int32_t) { return find(thread).error; }

}  // namespace nue::legacy::ps4::system::threads
