// Changing the host stack under a guest fiber: the system's fibers on Windows, a few instructions elsewhere.
#pragma once
#include <cstddef>

namespace nue::legacy::xone::kernel {
struct HostFiber;
HostFiber* host_fiber_from_thread();                        // the running thread becomes a fiber
void host_fiber_end_thread(HostFiber* fiber);               // and stops being one; called on it
HostFiber* host_fiber_create(size_t stack_bytes, void (*entry)(void*), void* argument);        // entry never returns
void host_fiber_destroy(HostFiber* fiber);                  // not the running one
void host_fiber_switch(HostFiber* from, HostFiber* to);
}  // namespace nue::legacy::xone::kernel
