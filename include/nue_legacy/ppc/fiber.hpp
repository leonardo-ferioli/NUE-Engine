// A stack of its own for a piece of the guest's execution: guest threads whose scheduler is code of the game (GameCube, Wii), coroutines and fibers (Wii U).
// A fiber runs on one host thread at a time. Written after src/legacy/xone/kernel/fiber_switch, which is private to that layer.
#pragma once
#include <cstddef>

namespace nue::legacy::ppc {

struct HostFiber;
HostFiber* fiber_from_thread();                         // the running thread becomes one; null when the host refuses
void fiber_end_thread(HostFiber* fiber);                // undoes it, on the same thread and from that fiber
HostFiber* fiber_create(size_t stack_bytes, void (*entry)(void* argument), void* argument);     // `entry` must not return. null: no memory
void fiber_destroy(HostFiber* fiber);                   // not the running one
void fiber_switch(HostFiber* from, HostFiber* to);      // `from` is the running one. Floating-point control registers travel with the fiber

}  // namespace nue::legacy::ppc
