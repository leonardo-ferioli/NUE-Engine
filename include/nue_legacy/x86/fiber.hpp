// A host stack of its own for a guest thread. The guest threads of a console with one processor take turns on one host thread: each is a fiber, and changing between
// them is a few instructions. Written after src/legacy/xone/kernel/fiber_switch, which is private to that layer.
#pragma once
#include <cstddef>

namespace nue::legacy::x86 {

struct HostFiber;
HostFiber* fiber_from_thread();                         // the running thread becomes one; null when the host refuses
void fiber_end_thread(HostFiber* fiber);                // undoes it, on the same thread and from that fiber
HostFiber* fiber_create(size_t stack_bytes, void (*entry)(void* argument), void* argument);     // `entry` must not return. null: no memory
void fiber_destroy(HostFiber* fiber);                   // not the running one
// `from` is the running one. Floating-point control registers travel with the fiber, and so does the C++ runtime's list of exceptions being handled; still, do not
// switch inside a `catch` block: Windows has no such list to move.
void fiber_switch(HostFiber* from, HostFiber* to);

}  // namespace nue::legacy::x86
