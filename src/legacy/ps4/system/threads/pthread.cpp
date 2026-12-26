// The thread object behind pthread.hpp, as far as the other parts need it to be built and tested before package ps4-kernel-threads writes the pthreads: every thread that asks
// has one, nobody can signal it, and nothing interrupts a wait.
#include "threads/pthread.hpp"

namespace nue::legacy::ps4::system {

Pthread& self() {
    Thread& t = current_thread();                      // not a thread_local of this file: a fiber may go on in another thread
    if (!t.owner) {
        auto* p = new Pthread;                         // kept: until ps4-kernel-threads nobody knows when the last user is gone
        p->id = t.id;
        p->name = t.name;
        p->stack_low = t.stack_low;
        p->stack_bytes = t.stack_high - t.stack_low;
        p->thread = &t;
        t.owner = p;
    }
    return *static_cast<Pthread*>(t.owner);
}
Pthread* from_handle(uint64_t) { return nullptr; }
void checkpoint(Pthread&) {}
void interrupt(Pthread&) {}

}  // namespace nue::legacy::ps4::system
