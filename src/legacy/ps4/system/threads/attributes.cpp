// pthread_attr_*: what a thread will be like.
#include "threads/attributes.hpp"
#include "threads/functions.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4::system::threads {
namespace {

std::atomic<uint64_t> g_default_stack{Pthread::kDefaultStack};

}  // namespace

void Attributes::renew() {
    *this = Attributes{};
    stack_bytes = g_default_stack;
}
Attributes* attributes_of(const uint64_t* variable) { return variable ? object_at<Attributes>(*variable) : nullptr; }

bool read_cpu_set(const CpuSet* set, uint64_t bytes, uint64_t& mask) {
    if (bytes < 1) return false;
    mask = 0;
    std::memcpy(&mask, set, size_t(std::min<uint64_t>(bytes, sizeof mask)));
    return true;
}
bool write_cpu_set(CpuSet* set, uint64_t bytes, uint64_t mask) {
    if (bytes < 1) return false;
    const CpuSet whole{{mask, 0}};
    std::memcpy(set, &whole, size_t(std::min<uint64_t>(bytes, sizeof whole)));
    return true;
}

int32_t default_priority(int32_t policy) { return policy == kOther ? 900 : kPriorityDefault; }
bool priority_fits(int32_t policy, int32_t priority) { return policy == kOther || (priority >= kPriorityHighest && priority <= kPriorityLowest); }

int32_t pthread_attr_init(uint64_t* attr) {
    if (!attr) return kEINVAL;
    Attributes* const a = stable<Attributes>().take();
    a->renew();
    *attr = reinterpret_cast<uint64_t>(a);
    return 0;
}
int32_t pthread_attr_destroy(uint64_t* attr) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    *attr = 0;
    stable<Attributes>().give(a);
    return 0;
}

int32_t pthread_attr_getstacksize(const uint64_t* attr, uint64_t* bytes) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !bytes) return kEINVAL;
    *bytes = a->stack_bytes;
    return 0;
}
int32_t pthread_attr_setstacksize(uint64_t* attr, uint64_t bytes) {
    Attributes* const a = attributes_of(attr);
    if (!a || bytes < kStackMinimum) return kEINVAL;
    a->stack_bytes = bytes;
    return 0;
}
int32_t pthread_attr_getstackaddr(const uint64_t* attr, uint64_t* address) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !address) return kEINVAL;
    *address = a->stack;
    return 0;
}
int32_t pthread_attr_setstackaddr(uint64_t* attr, uint64_t address) {
    Attributes* const a = attributes_of(attr);
    if (!a || !address) return kEINVAL;
    a->stack = address;
    return 0;
}
int32_t pthread_attr_getstack(const uint64_t* attr, uint64_t* address, uint64_t* bytes) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !address || !bytes) return kEINVAL;
    *address = a->stack;
    *bytes = a->stack_bytes;
    return 0;
}
int32_t pthread_attr_setstack(uint64_t* attr, uint64_t address, uint64_t bytes) {
    Attributes* const a = attributes_of(attr);
    if (!a || !address || bytes < kStackMinimum) return kEINVAL;
    a->stack = address;
    a->stack_bytes = bytes;
    return 0;
}
int32_t pthread_attr_getguardsize(const uint64_t* attr, uint64_t* bytes) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !bytes) return kEINVAL;
    *bytes = a->guard_bytes;
    return 0;
}
int32_t pthread_attr_setguardsize(uint64_t* attr, uint64_t bytes) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    a->guard_bytes = bytes;
    return 0;
}

int32_t pthread_attr_getdetachstate(const uint64_t* attr, int32_t* state) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !state) return kEINVAL;
    *state = a->detached ? 1 : 0;
    return 0;
}
int32_t pthread_attr_setdetachstate(uint64_t* attr, int32_t state) {
    Attributes* const a = attributes_of(attr);
    if (!a || (state != 0 && state != 1)) return kEINVAL;
    a->detached = state == 1;
    return 0;
}
int32_t pthread_attr_getinheritsched(const uint64_t* attr, int32_t* inherit) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !inherit) return kEINVAL;
    *inherit = a->inherit;
    return 0;
}
int32_t pthread_attr_setinheritsched(uint64_t* attr, int32_t inherit) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    if (inherit != kExplicitSched && inherit != kInheritSched) return kEOPNOTSUPP;
    a->inherit = inherit;
    return 0;
}
int32_t pthread_attr_getschedpolicy(const uint64_t* attr, int32_t* policy) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !policy) return kEINVAL;
    *policy = a->policy;
    return 0;
}
int32_t pthread_attr_setschedpolicy(uint64_t* attr, int32_t policy) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    if (policy < kFifo || policy > kRoundRobin) return kEOPNOTSUPP;
    a->policy = policy;
    a->priority = default_priority(policy);
    return 0;
}
int32_t pthread_attr_getschedparam(const uint64_t* attr, int32_t* priority) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !priority) return kEINVAL;
    *priority = a->priority;
    return 0;
}
int32_t pthread_attr_setschedparam(uint64_t* attr, const int32_t* priority) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    if (!priority || !priority_fits(a->policy, *priority)) return kEOPNOTSUPP;
    a->priority = *priority;
    return 0;
}
int32_t pthread_attr_getscope(const uint64_t* attr, int32_t* scope) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !scope) return kEINVAL;
    *scope = a->scope;
    return 0;
}
int32_t pthread_attr_setscope(uint64_t* attr, int32_t scope) {
    Attributes* const a = attributes_of(attr);
    if (!a || (scope != kScopeProcess && scope != kScopeSystem)) return kEINVAL;
    a->scope = scope;
    return 0;
}
int32_t pthread_attr_getsolosched_np(const uint64_t* attr, int32_t* solo) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !solo) return kEINVAL;
    *solo = a->solo;
    return 0;
}
int32_t pthread_attr_setsolosched_np(uint64_t* attr, int32_t solo) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    a->solo = solo;
    return 0;
}
int32_t pthread_attr_setcreatesuspend_np(uint64_t* attr) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    a->suspended = true;
    return 0;
}

int32_t pthread_attr_getaffinity_np(const uint64_t* attr, uint64_t bytes, CpuSet* set) {
    const Attributes* const a = attributes_of(attr);
    return a && set && write_cpu_set(set, bytes, a->has_affinity ? a->affinity : kEveryCore) ? 0 : kEINVAL;
}
int32_t pthread_attr_setaffinity_np(uint64_t* attr, uint64_t bytes, const CpuSet* set) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    a->has_affinity = set && read_cpu_set(set, bytes, a->affinity);                     // without a set: as if it had never been given
    return 0;
}
int32_t attr_getaffinity(const uint64_t* attr, uint64_t* mask) {
    const Attributes* const a = attributes_of(attr);
    if (!a || !mask) return kEINVAL;
    *mask = a->has_affinity ? a->affinity : kEveryCore;
    return 0;
}
int32_t attr_setaffinity(uint64_t* attr, uint64_t mask) {
    Attributes* const a = attributes_of(attr);
    if (!a) return kEINVAL;
    a->has_affinity = true;
    a->affinity = mask;
    return 0;
}

// The attributes of a thread that lives, in an attribute object that the title has initialised: how garbage collectors find a thread's stack.
int32_t pthread_attr_get_np(uint64_t thread, uint64_t* attr) {
    Attributes* const a = attributes_of(attr);
    if (!thread || !a) return kEINVAL;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    std::lock_guard lock(t->mutex);
    if (t->finished) return kESRCH;
    a->policy = t->policy;
    a->priority = t->priority;
    a->inherit = t->inherit;
    a->scope = t->scope;
    a->detached = t->detached;
    a->suspended = false;
    a->stack = t->stack_low;
    a->stack_bytes = t->stack_bytes;
    a->guard_bytes = t->guard_bytes;
    a->has_affinity = true;
    a->affinity = t->affinity;
    return 0;
}

int32_t pthread_set_defaultstacksize_np(uint64_t bytes) {
    if (bytes < kStackMinimum) return kEINVAL;
    g_default_stack = bytes;
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
