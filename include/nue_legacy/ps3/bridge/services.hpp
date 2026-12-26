// What the kernel does for the other modules: the sound's clock tick arrives in the game as an event, the RSX's interrupts as calls on a guest thread. ps3/system
// implements it and gives it to the runtime; graphics, sound, input and network ask for it here, and work without a kernel in their own tests (a fake).
#pragma once
#include <cstdint>
#include <functional>

namespace nue::legacy::ps3 {

struct Event { uint64_t source, data1, data2, data3; };

class Services {
public:
    virtual ~Services() = default;
    virtual int32_t send_event(uint64_t queue_key, const Event& event) = 0;                  // to the queue with that IPC key. An error of the console, or 0
    virtual int32_t send_event_to(uint32_t queue_id, const Event& event) = 0;
    // Runs guest functions (descriptors) one after the other on a guest thread of the layer's, as an interrupt thread of the system does.
    virtual void call_later(uint32_t descriptor, uint64_t argument) = 0;
    virtual uint64_t microseconds() = 0;                                                     // since the process began: sys_time_get_system_time
    virtual void wait(uint64_t microseconds) = 0;                                            // the running guest thread sleeps
    // Callbacks that the game collects with cellSysutilCheckCallback: `run` is called there, on the game's thread.
    virtual void on_check_callback(std::function<void()> run) = 0;
};
void set_services(Services* services);
Services& services();                                           // stops with a message when no kernel is there

}  // namespace nue::legacy::ps3
