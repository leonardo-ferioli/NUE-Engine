// The threads of the Concurrency Runtime's default scheduler: as many tasks at a time as the title sees cores, and one more for each that waits inside the
// runtime (an event, a lock, other tasks). A wait of kernelx's does not count, as on the console.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

namespace nue::legacy::xone::crt::pool {

struct Task {
    void (*run)(X64Context& c, void* owner, void* data);
    void *owner, *data;
    uint32_t thread;                                        // the title's thread that left it
};
void post(void (*run)(X64Context&, void*, void*), void* owner, void* data);        // in the order they come
bool take_back(const void* owner, Task& out);               // the last one of that owner that this thread left, if nobody has begun it

// Around a wait inside the runtime. On other threads it does nothing.
class Waiting {
public:
    Waiting();
    ~Waiting();
    Waiting(const Waiting&) = delete;
    Waiting& operator=(const Waiting&) = delete;
private:
    const bool counted_;
};
void oversubscribe(bool begin);                             // the task is going to wait outside the runtime, or has finished

}  // namespace nue::legacy::xone::crt::pool
