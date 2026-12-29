#include "process/system_calls.hpp"
#include "process/errno.hpp"
#include "process/functions.hpp"

#include "nue_legacy/ps4/bridge/library.hpp"
#include "threads/pthread.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ps4::system::process {
namespace {

// The function by its name, whichever folder of the layer has it. 0: none, or one that would only stop the title with its own name.
uint64_t function_named(const char* name) {
    const Nid nid = nid_of(name);
    for (const char* library : {"libkernel", "libScePosix"})
        if (const Export* const e = find_export(library, nid); e && e->address) return resolve_import(library, nid);
    return 0;
}

SystemCallResult failed() { const int32_t e = get_errno(); return {0, e ? e : kEINVAL}; }
SystemCallResult answer(SystemCallWay way, uint64_t value) {
    switch (way) {
    case SystemCallWay::Posix: if (uint32_t(value) == ~0u) return failed(); return {uint32_t(value), 0};
    case SystemCallWay::PosixLong: if (value == ~uint64_t(0)) return failed(); return {value, 0};
    case SystemCallWay::Kernel: if (uint32_t(value) >> 16 == 0x8002) return {0, int32_t(value & 0xFFFF)}; return {uint32_t(value), 0};
    default: return {uint32_t(value), 0};
    }
}

}  // namespace

SystemCallResult run_system_call(X64Context& c, uint64_t number, const uint64_t (&a)[6]) {
    checkpoint(self());
    char place[128];
    const auto from = [&] { return x64::describe(x64_load_plain<uint64_t>(c.r[RSP]), place, sizeof place); };
    const SystemCall* const call = system_call_of(number);
    if (!call) x64::fatal("the title issues system call %llu, which this console does not have (in %s)", static_cast<unsigned long long>(number), from());
    if (call->own) {
        const int64_t r = call->own(c, a);
        return r < 0 ? SystemCallResult{0, int32_t(-r)} : SystemCallResult{uint64_t(r), 0};
    }
    const uint64_t function = call->way == SystemCallWay::None ? 0 : function_named(call->function);
    if (!function) x64::fatal("system call %llu (%s) is not implemented (in %s)", static_cast<unsigned long long>(number), call->function, from());
    const int32_t before = get_errno();                                     // the kernel does not know the title's errno
    set_errno(0);
    const SystemCallResult r = answer(call->way, call_guest<uint64_t>(c, function, a[0], a[1], a[2], a[3], a[4], a[5]));
    set_errno(before);
    return r;
}

void system_call(X64Context& c) {
    uint64_t number = c.r[RAX], a[6] = {c.r[RDI], c.r[RSI], c.r[RDX], c.r[R10], c.r[R8], c.r[R9]};
    if (number == 0 || number == 198) {                                     // `syscall` and `__syscall`: the number is the first argument
        number = a[0];
        std::copy(a + 1, a + 6, a);
        a[5] = x64_load_plain<uint64_t>(c.r[RSP] + 8);
    }
    uint64_t kept[16];
    std::copy(std::begin(c.r), std::end(c.r), kept);
    const SystemCallResult r = run_system_call(c, number, a);
    std::copy(std::begin(kept), std::end(kept), c.r);                       // the instruction changes rax, rcx and r11, and nothing else
    c.r[RAX] = r.error ? uint64_t(uint32_t(r.error)) : r.value;
    c.cf = r.error != 0;
}

// The C function of that name.
int64_t title_syscall(X64Context& c, uint64_t number, uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g) {
    const SystemCallResult r = run_system_call(c, uint32_t(number), {a, b, d, e, f, g});
    return r.error ? posix_error(r.error) : int64_t(r.value);
}

}  // namespace nue::legacy::ps4::system::process
