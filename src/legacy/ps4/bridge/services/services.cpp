// What answers before the system layer is there (services.hpp), errors, and the places where a title stops (host_program.hpp).
#include "nue_legacy/ps4/bridge/host_program.hpp"

#include "nue/core.h"

#include <cerrno>
#include <cstring>
#include <map>
#include <mutex>

namespace nue::legacy::ps4 {
namespace {

int64_t started_ns() { static const int64_t t = nue_time_ns(); return t; }
thread_local int32_t t_errno = 0;

int32_t no_queue(uint64_t, const KernelEvent&) { NUE_LOGW("ps4", "an event for a queue, and there is no system layer"); return kernel_error(kENOSYS); }
int32_t no_queue_delete(uint64_t, uint64_t, int16_t) { return kernel_error(kENOSYS); }
void no_trigger(uint64_t, int16_t, uint32_t, uint64_t) {}
uint64_t process_time() { const int64_t start = started_ns(); return uint64_t(nue_time_ns() - start) / 1000; }
uint64_t tsc() { const uint64_t ns = uint64_t(nue_time_ns()); return ns + ns / 1000 * 594 + ns % 1000 * 594 / 1000; }         // 1.594 GHz
void sleep_until(uint64_t us) { const int64_t start = started_ns(); nue_sleep_until_ns(start + int64_t(us) * 1000, NUE_SLEEP_PRECISE); }
bool no_path(const char*, bool, std::string&) { return false; }

struct Table { std::mutex mutex; std::map<int32_t, Descriptor> numbers; };
Table& descriptors() { static auto* t = new Table; return *t; }
int32_t add_descriptor(const Descriptor& d) {          // the lowest free number, as on the console; 0 to 2 are its own
    Table& t = descriptors();
    std::lock_guard lock(t.mutex);
    int32_t n = 3;
    while (t.numbers.count(n)) ++n;
    t.numbers[n] = d;
    return n;
}
bool find_descriptor(int32_t n, Descriptor& out) {
    Table& t = descriptors();
    std::lock_guard lock(t.mutex);
    const auto it = t.numbers.find(n);
    if (it == t.numbers.end()) return false;
    out = it->second;
    return true;
}
void remove_descriptor(int32_t n) { Table& t = descriptors(); std::lock_guard lock(t.mutex); t.numbers.erase(n); }
void system_call(X64Context& c) { x64::fatal("ps4: system call %llu, and nobody answers system calls", static_cast<unsigned long long>(c.r[x64::RAX])); }

Services defaults() {
    Services s{};
    s.add_event = &no_queue;
    s.delete_event = &no_queue_delete;
    s.trigger_event = &no_trigger;
    s.process_time_us = &process_time;
    s.tsc = &tsc;
    s.sleep_until_us = &sleep_until;
    s.resolve_path = &no_path;
    s.add_descriptor = &add_descriptor;
    s.find_descriptor = &find_descriptor;
    s.remove_descriptor = &remove_descriptor;
    s.set_errno = [](int32_t v) { t_errno = v; };
    s.get_errno = [] { return t_errno; };
    s.initial_user = []() -> int32_t { return 1; };
    s.in_background = [] { return false; };
    s.system_call = &system_call;
    return s;
}
Services& table() { static Services s = defaults(); return s; }

}  // namespace

const Services& services() { return table(); }
void set_services(const Services& n) {
    Services s = defaults();
    if (n.add_event) s.add_event = n.add_event;
    if (n.delete_event) s.delete_event = n.delete_event;
    if (n.trigger_event) s.trigger_event = n.trigger_event;
    if (n.process_time_us) s.process_time_us = n.process_time_us;
    if (n.tsc) s.tsc = n.tsc;
    if (n.sleep_until_us) s.sleep_until_us = n.sleep_until_us;
    if (n.resolve_path) s.resolve_path = n.resolve_path;
    if (n.add_descriptor && n.find_descriptor && n.remove_descriptor) { s.add_descriptor = n.add_descriptor; s.find_descriptor = n.find_descriptor; s.remove_descriptor = n.remove_descriptor; }
    if (n.set_errno) s.set_errno = n.set_errno;
    if (n.get_errno) s.get_errno = n.get_errno;
    if (n.initial_user) s.initial_user = n.initial_user;
    if (n.in_background) s.in_background = n.in_background;
    if (n.system_call) s.system_call = n.system_call;
    table() = s;
}

int32_t posix_error(int32_t errno_number) { services().set_errno(errno_number); return -1; }

int32_t errno_of_host(int e) {
    switch (e) {
    case 0: return 0;
    case EPERM: return kEPERM; case ENOENT: return kENOENT; case EINTR: return kEINTR; case EIO: return kEIO; case EBADF: return kEBADF; case ENOMEM: return kENOMEM;
    case EACCES: return kEACCES; case EBUSY: return kEBUSY; case EEXIST: return kEEXIST; case EXDEV: return kEXDEV; case ENODEV: return kENODEV; case ENOTDIR: return kENOTDIR;
    case EISDIR: return kEISDIR; case EINVAL: return kEINVAL; case ENFILE: return kENFILE; case EMFILE: return kEMFILE; case EFBIG: return kEFBIG; case ENOSPC: return kENOSPC;
    case ESPIPE: return kESPIPE; case EROFS: return kEROFS; case EPIPE: return kEPIPE; case EDOM: return kEDOM; case ERANGE: return kERANGE; case EAGAIN: return kEAGAIN;
    case EDEADLK: return kEDEADLK; case ENAMETOOLONG: return kENAMETOOLONG; case ENOTEMPTY: return kENOTEMPTY; case ENOSYS: return kENOSYS;
    default: return kEIO;
    }
}

void trap(X64Context& c, uint64_t address, const char* why) {
    char where[96];
    x64::fatal("ps4: the program stopped at %s: %s (rdi %llx, rsi %llx, rax %llx)", x64::describe(address, where, sizeof where), why ? why : "trap", static_cast<unsigned long long>(c.r[x64::RDI]),
               static_cast<unsigned long long>(c.r[x64::RSI]), static_cast<unsigned long long>(c.r[x64::RAX]));
}
void unhandled(X64Context& c, uint32_t code, const char* type, const char* why) {
    uint64_t from = 0;                                 // where the function that throws returns to
    if (c.r[x64::RSP] && !(c.r[x64::RSP] & 7)) std::memcpy(&from, X64_MEM(c.r[x64::RSP]), 8);
    char where[96];
    x64::fatal("ps4: an exception nobody caught, thrown at %s: %x %s: %s", x64::describe(from, where, sizeof where), code, type ? type : "", why ? why : "");
}

}  // namespace nue::legacy::ps4
