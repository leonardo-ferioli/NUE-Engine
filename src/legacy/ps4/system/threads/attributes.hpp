// What pthread_attr_t and ScePthreadAttr point to.
#pragma once
#include "threads/pthread.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::threads {

inline constexpr int32_t kExplicitSched = 0, kInheritSched = 4, kScopeProcess = 0, kScopeSystem = 2;
inline constexpr uint64_t kStackMinimum = 16 << 10;
inline constexpr uint64_t kEveryCore = ~uint64_t(0);

struct Attributes {
    int32_t policy = kFifo, inherit = kInheritSched, priority = kPriorityDefault, scope = kScopeSystem, solo = 0;
    bool detached = false, suspended = false, has_affinity = false;
    uint64_t affinity = 0;
    uint64_t stack = 0;                              // memory of the title's own, its lowest address; 0: the system makes one
    uint64_t stack_bytes = 0, guard_bytes = Pthread::kDefaultGuard;
    void renew();                                    // as pthread_attr_init leaves it
};
// Null: the variable has no attributes (not initialised, or destroyed).
Attributes* attributes_of(const uint64_t* variable);

struct CpuSet { uint64_t bits[2]; };                 // cpuset_t: 128 processors, of which the console has eight
// `bytes` is what the title says that its cpuset_t has. False: too small to hold one of the console's processors.
bool read_cpu_set(const CpuSet* set, uint64_t bytes, uint64_t& mask);
bool write_cpu_set(CpuSet* set, uint64_t bytes, uint64_t mask);
uint64_t cores_of(uint64_t mask);                    // without those that the console does not have

int32_t default_priority(int32_t policy);            // of a policy that exists
bool priority_fits(int32_t policy, int32_t priority);

}  // namespace nue::legacy::ps4::system::threads
