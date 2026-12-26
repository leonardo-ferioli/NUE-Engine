// A stack of its own for a piece of the guest's execution: threads that the game's own code switches (Nintendo DS), the one running thread of a console core
// (Nintendo 3DS, Switch), coroutines and fibers of a title (Switch). A fiber runs on one host thread at a time. Written after src/legacy/xone/kernel/fiber_switch,
// which is private to that layer.
#pragma once
#include <cstddef>

namespace nue::legacy::arm {

struct Fiber;
Fiber* fiber_from_thread();                             // the running thread becomes one; null when the host refuses
void fiber_end_thread(Fiber* fiber);                    // undoes it, on the same thread and from that fiber
Fiber* fiber_create(size_t stack_bytes, void (*entry)(void* argument), void* argument);     // `entry` must not return. null: no memory
void fiber_destroy(Fiber* fiber);                       // not the running one
void fiber_switch(Fiber* from, Fiber* to);              // `from` is the running one. Floating-point control registers travel with the fiber

}  // namespace nue::legacy::arm
