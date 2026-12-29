// What the title's C library registers with libkernel about thread-local objects (thread_atexit.hpp).
#include "threads/thread_atexit.hpp"
#include "threads/functions.hpp"
#include "threads/life.hpp"

#include <atomic>
#include <map>
#include <mutex>

namespace nue::legacy::ps4::system {
namespace threads {
namespace {

std::atomic<uint64_t> g_destructors{0};                     // void (): runs those of the calling thread
std::atomic<uint64_t> g_count{0};                           // int (int32_t module): how many the calling thread has of that module
std::atomic<uint64_t> g_report{0};                          // void (int32_t module): the module goes; its list is not to be touched any more

std::mutex g_mutex;
std::map<int32_t, int32_t> g_waiting;                       // by module: registered and not run yet, of all threads

int32_t change(uint64_t address, int32_t by) {
    const Module* const m = module_at(address);
    if (!m) return -1;
    std::lock_guard lock(g_mutex);
    g_waiting[m->handle] += by;
    return 0;
}

}  // namespace

void _sceKernelSetThreadDtors(uint64_t function) { g_destructors = function; }
void _sceKernelSetThreadAtexitCount(uint64_t function) { g_count = function; }
void _sceKernelSetThreadAtexitReport(uint64_t function) { g_report = function; }
int32_t _sceKernelRtldThreadAtexitIncrement(uint64_t address) { return change(address, 1); }
int32_t _sceKernelRtldThreadAtexitDecrement(uint64_t address) { return change(address, -1); }

void run_thread_destructors(X64Context& c) { if (const uint64_t f = g_destructors) call_guest(c, f); }

}  // namespace threads

bool may_unload(X64Context& c, const Module& module) {
    int32_t waiting = 0;
    {
        std::lock_guard lock(threads::g_mutex);
        const auto found = threads::g_waiting.find(module.handle);
        if (found != threads::g_waiting.end()) waiting = found->second;
    }
    if (waiting) {
        const uint64_t count = threads::g_count;
        if (!count || call_guest<int32_t>(c, count, module.handle) != waiting) return false;
    }
    if (const uint64_t report = threads::g_report) call_guest(c, report, module.handle);
    return true;
}

}  // namespace nue::legacy::ps4::system
