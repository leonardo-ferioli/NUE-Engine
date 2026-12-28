#include "ke/ke.hpp"

namespace nue::legacy::xbox::system {

void add_ke(Kernel& k) {
    using namespace ke;
    Exports& e = k.bridge.exports();
    add_interlocked(e);
    add_waits(e);
    add_events(e);
    add_mutants(k);
    add_semaphores(e);
    add_timers(e);
    add_timer_objects(k);
    add_apcs(e);
    add_queues(e);
    add_completion_ports(k);
    add_device_queues(e);
    add_levels(e);
    add_interrupts(e);
    add_thread_calls(e);
    add_time_calls(e);
    add_float_state(e);
}

}  // namespace nue::legacy::xbox::system
