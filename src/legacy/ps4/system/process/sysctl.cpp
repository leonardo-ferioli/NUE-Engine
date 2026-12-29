// sysctl: what the kernel says about itself under a name. Those that C libraries and engines ask for; another name is ENOENT and a line in the log.
#include "process/functions.hpp"
#include "process/log.hpp"
#include "process/random.hpp"

#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>

namespace nue::legacy::ps4::system::process {
namespace {

enum class Kind : uint8_t { Int, Long, Text, Random };
struct Value { Kind kind; uint64_t number; const char* text; };
struct Node {
    int32_t first, second;                                                  // its numbers. Those from 256 on are given out when a kernel starts: nobody may know them beforehand
    const char* name;
    Value (*value)();
};
constexpr int32_t kKernel = 1, kHardware = 6, kMachine = 7, kDevices = 0x100, kGiven = 0x100;
constexpr uint64_t kMostRandom = 256;

Value of(int32_t v) { return {Kind::Int, uint64_t(uint32_t(v)), nullptr}; }
Value of(uint64_t v) { return {Kind::Long, v, nullptr}; }
Value of(const char* v) { return {Kind::Text, 0, v}; }
bool neo() { return system_configuration().neo; }
constexpr uint64_t kGiB = uint64_t(1) << 30;

constexpr Node kNodes[] = {
    {kKernel, 1, "kern.ostype", [] { return of("FreeBSD"); }},
    {kKernel, 2, "kern.osrelease", [] { return of("9.0-RELEASE"); }},
    {kKernel, 7, "kern.maxfiles", [] { return of(kMaxDescriptorsOfProcess); }},
    {kKernel, 8, "kern.argmax", [] { return of(262144); }},
    {kKernel, 24, "kern.osreldate", [] { return of(900044); }},
    {kKernel, 27, "kern.maxfilesperproc", [] { return of(kMaxDescriptorsOfProcess); }},
    {kKernel, 37, "kern.arandom", [] { return Value{Kind::Random, 0, nullptr}; }},                              // bytes nobody can guess, as many as fit
    {kKernel, kGiven, "kern.neomode", [] { return of(int32_t(neo())); }},
    {kKernel, kGiven + 1, "kern.neomode_switch", [] { return of(int32_t(neo())); }},
    {kKernel, kGiven + 2, "kern.proc.ptc", [] { return of(services().tsc()); }},                               // the clock of the process
    {kHardware, 1, "hw.machine", [] { return of("amd64"); }},
    {kHardware, 2, "hw.model", [] { return of("AMD x86-64 (Jaguar)"); }},
    {kHardware, 3, "hw.ncpu", [] { return of(8); }},
    {kHardware, 4, "hw.byteorder", [] { return of(1234); }},
    {kHardware, 5, "hw.physmem", [] { return of(8 * kGiB); }},
    {kHardware, 6, "hw.usermem", [] { return of(5 * kGiB); }},
    {kHardware, 7, "hw.pagesize", [] { return of(16384); }},
    {kHardware, 10, "hw.floatingpoint", [] { return of(1); }},
    {kHardware, 11, "hw.machine_arch", [] { return of("amd64"); }},
    {kHardware, 12, "hw.realmem", [] { return of(8 * kGiB); }},
    {kMachine, kGiven, "machdep.tsc_freq", [] { return of(sceKernelGetCpuFrequency()); }},
    {kMachine, kGiven + 1, "machdep.bootparams.base_ps4_mode", [] { return of(int32_t(!neo())); }},
    {kDevices, kGiven, "dev.cpu.0.freq", [] { return of(int32_t(sceKernelGetCpuFrequency() / 1'000'000)); }},
};

int32_t give(const void* value, uint64_t bytes, void* old, uint64_t* old_bytes) {                              // 0 or an errno
    if (!old_bytes) return 0;
    if (!old) { *old_bytes = bytes; return 0; }                             // how large it is
    const uint64_t room = *old_bytes, n = std::min(room, bytes);
    std::memcpy(old, value, size_t(n));
    *old_bytes = n;
    return room < bytes ? kENOMEM : 0;                                      // what fits is there all the same
}
int32_t read(const Node& node, void* old, uint64_t* old_bytes, const void* fresh, uint64_t fresh_bytes) {
    if (fresh && fresh_bytes) return kEPERM;
    const Value v = node.value();
    if (v.kind == Kind::Text) return give(v.text, std::strlen(v.text) + 1, old, old_bytes);
    if (v.kind == Kind::Long) return give(&v.number, 8, old, old_bytes);
    if (v.kind == Kind::Random) {
        if (!old || !old_bytes) return kEFAULT;
        *old_bytes = std::min(*old_bytes, kMostRandom);
        random_bytes(old, size_t(*old_bytes));
        return 0;
    }
    const uint32_t number = uint32_t(v.number);
    return give(&number, 4, old, old_bytes);
}
const Node* named(std::string_view name) {
    const auto* const place = std::find_if(std::begin(kNodes), std::end(kNodes), [&](const Node& n) { return name == n.name; });
    if (place != std::end(kNodes)) return place;
    log_once("sysctl: " + std::string(name) + " is not known here");
    return nullptr;
}
int32_t posix(int32_t error) { return error ? posix_error(error) : 0; }

}  // namespace

int32_t sysctl(const int32_t* name, uint32_t count, void* old, uint64_t* old_bytes, const void* fresh, uint64_t fresh_bytes) {
    if (!name) return posix_error(kEFAULT);
    if (count < 2 || count > 24) return posix_error(kEINVAL);
    for (const Node& n : kNodes) if (count == 2 && n.first == name[0] && n.second == name[1]) return posix(read(n, old, old_bytes, fresh, fresh_bytes));
    std::string text = "sysctl: the numbers";
    for (uint32_t i = 0; i < count; ++i) text += " " + std::to_string(name[i]);
    log_once(text + " are not known here");
    return posix_error(kENOENT);
}
int32_t sysctlbyname(const char* name, void* old, uint64_t* old_bytes, const void* fresh, uint64_t fresh_bytes) {
    if (!name) return posix_error(kEFAULT);
    const Node* const n = named(name);
    return n ? posix(read(*n, old, old_bytes, fresh, fresh_bytes)) : posix_error(kENOENT);
}
int32_t sysctlnametomib(const char* name, int32_t* out, uint64_t* count) {
    if (!name || !out || !count) return posix_error(kEFAULT);
    const Node* const n = named(name);
    if (!n) return posix_error(kENOENT);
    if (*count < 2) return posix_error(kENOMEM);
    out[0] = n->first;
    out[1] = n->second;
    *count = 2;
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
