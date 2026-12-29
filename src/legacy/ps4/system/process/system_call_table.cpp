// The numbers of the console's kernel: FreeBSD 9's (sys/kern/syscalls.master) up to 531, and from there the console's own.
#include "process/functions.hpp"
#include "process/system_calls.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ps4::system::process {
namespace {

using enum SystemCallWay;

template <class T> T* at(uint64_t address) { return reinterpret_cast<T*>(static_cast<uintptr_t>(address)); }

int64_t leave(X64Context&, const uint64_t* a) { exit_title(int32_t(a[0])); }
int64_t leave_thread(X64Context&, const uint64_t*) { exit_thread(0); }
int64_t thread_number(X64Context&, const uint64_t* a) {
    if (!a[0]) return -kEFAULT;
    *at<int64_t>(a[0]) = current_thread().id;
    return 0;
}
int64_t segment_bases(X64Context& c, const uint64_t* a) {                   // sysarch, for the four things a program of 64 bits asks of it
    if (!a[1]) return -kEFAULT;
    uint64_t& value = *at<uint64_t>(a[1]);
    switch (a[0]) {
    case 128: value = c.fs_base; return 0;
    case 129: c.fs_base = value; return 0;
    case 130: value = c.gs_base; return 0;
    case 131: c.gs_base = value; return 0;
    default: return -kEINVAL;
    }
}
int64_t process_parameters(X64Context&, const uint64_t* a) {
    if (!a[0]) return -kEFAULT;
    *at<uint64_t>(a[0]) = sceKernelGetProcParam();
    return 0;
}
int64_t nothing_to_do(X64Context&, const uint64_t*) { return 0; }           // the modules are linked before the title starts
int64_t module_information(X64Context&, const uint64_t* a) {
    const int32_t r = sceKernelGetModuleInfoInternal(int32_t(a[0]), at<ModuleInfoEx>(a[2]));
    return r ? -int64_t(uint32_t(r) & 0xFFFF) : 0;
}

constexpr SystemCall kCalls[] = {
    {1, "exit", None, leave}, {2, "fork", None}, {3, "read", PosixLong}, {4, "write", PosixLong}, {5, "open", Posix}, {6, "close", Posix}, {7, "wait4", None}, {10, "unlink", Posix},
    {12, "chdir", Posix}, {15, "chmod", Posix}, {20, "getpid", Plain}, {23, "setuid", None}, {24, "getuid", Plain}, {25, "geteuid", Plain}, {26, "ptrace", None}, {27, "recvmsg", PosixLong},
    {28, "sendmsg", PosixLong}, {29, "recvfrom", PosixLong}, {30, "accept", Posix}, {31, "getpeername", Posix}, {32, "getsockname", Posix}, {33, "access", Posix}, {36, "sync", Plain},
    {37, "kill", Posix}, {39, "getppid", Plain}, {41, "dup", Posix}, {42, "pipe", None}, {43, "getegid", Plain}, {47, "getgid", Plain}, {53, "sigaltstack", Posix}, {54, "ioctl", Posix},
    {55, "reboot", None}, {59, "execve", None}, {65, "msync", Posix}, {73, "munmap", Posix}, {74, "mprotect", Posix}, {75, "madvise", Posix}, {79, "getgroups", None},
    {80, "setgroups", None}, {83, "setitimer", None}, {89, "getdtablesize", Plain}, {90, "dup2", Posix}, {92, "fcntl", Posix}, {93, "select", Posix}, {95, "fsync", Posix},
    {96, "setpriority", None}, {97, "socket", Posix}, {98, "connect", Posix}, {100, "getpriority", None}, {104, "bind", Posix}, {105, "setsockopt", Posix}, {106, "listen", Posix},
    {116, "gettimeofday", Posix}, {117, "getrusage", Posix}, {118, "getsockopt", Posix}, {120, "readv", PosixLong}, {121, "writev", PosixLong}, {122, "settimeofday", None},
    {124, "fchmod", Posix}, {128, "rename", Posix}, {131, "flock", Posix}, {133, "sendto", PosixLong}, {134, "shutdown", Posix}, {135, "socketpair", None}, {136, "mkdir", Posix},
    {137, "rmdir", Posix}, {138, "utimes", Posix}, {147, "setsid", None}, {165, "sysarch", None, segment_bases}, {182, "setegid", None}, {183, "seteuid", None}, {188, "stat", Posix},
    {189, "fstat", Posix}, {190, "lstat", Posix}, {191, "pathconf", PosixLong}, {192, "fpathconf", PosixLong}, {194, "getrlimit", Posix}, {195, "setrlimit", Posix},
    {196, "getdirentries", PosixLong}, {202, "sysctl", Posix}, {203, "mlock", Posix}, {204, "munlock", Posix}, {206, "futimes", Posix}, {209, "poll", Posix}, {232, "clock_gettime", Posix},
    {233, "clock_settime", None}, {234, "clock_getres", Posix}, {235, "ktimer_create", None}, {236, "ktimer_delete", None}, {237, "ktimer_settime", None}, {238, "ktimer_gettime", None},
    {240, "nanosleep", Posix}, {251, "rfork", None}, {253, "issetugid", Plain}, {272, "getdents", PosixLong}, {289, "preadv", PosixLong}, {290, "pwritev", PosixLong}, {310, "getsid", None},
    {324, "mlockall", Posix}, {325, "munlockall", Posix}, {327, "sched_setparam", None}, {328, "sched_getparam", None}, {329, "sched_setscheduler", None}, {330, "sched_getscheduler", None},
    {331, "sched_yield", Posix}, {332, "sched_get_priority_max", Posix}, {333, "sched_get_priority_min", Posix}, {334, "sched_rr_get_interval", None}, {340, "sigprocmask", Posix},
    {341, "sigsuspend", Posix}, {343, "sigpending", Posix}, {345, "sigtimedwait", Posix}, {346, "sigwaitinfo", Posix}, {362, "kqueue", Posix}, {363, "kevent", Posix},
    {392, "uuidgen", None}, {393, "sendfile", None}, {416, "sigaction", Posix}, {417, "sigreturn", None}, {421, "getcontext", None}, {422, "setcontext", None}, {423, "swapcontext", None},
    {429, "sigwait", Plain}, {430, "thr_create", None}, {431, "thr_exit", None, leave_thread}, {432, "thr_self", None, thread_number}, {433, "thr_kill", None}, {441, "ksem_timedwait", None},
    {442, "thr_suspend", None}, {443, "thr_wake", None}, {454, "_umtx_op", Posix}, {455, "thr_new", None}, {456, "sigqueue", Posix}, {464, "thr_set_name", None}, {466, "rtprio_thread", None},
    {475, "pread", PosixLong}, {476, "pwrite", PosixLong}, {477, "mmap", PosixLong}, {478, "lseek", PosixLong}, {479, "truncate", Posix}, {480, "ftruncate", Posix}, {481, "thr_kill2", None},
    {482, "shm_open", None}, {483, "shm_unlink", None}, {486, "cpuset_getid", None}, {487, "cpuset_getaffinity", None}, {488, "cpuset_setaffinity", None}, {499, "openat", Posix},
    {522, "pselect", Posix},

    {532, "__sys_regmgr_call", Posix}, {533, "jitshm_create", None}, {538, "evf_create", None}, {539, "evf_delete", None}, {540, "evf_open", None}, {541, "evf_close", None},
    {542, "evf_wait", None}, {543, "evf_trywait", None}, {544, "evf_set", None}, {545, "evf_clear", None}, {546, "evf_cancel", None}, {547, "query_memory_protection", None},
    {548, "batch_map", None}, {549, "osem_create", None}, {550, "osem_delete", None}, {551, "osem_open", None}, {552, "osem_close", None}, {553, "osem_wait", None}, {554, "osem_trywait", None},
    {555, "osem_post", None}, {556, "osem_cancel", None}, {557, "namedobj_create", None}, {572, "sceKernelVirtualQuery", Kernel}, {586, "dmem_container", None},
    {591, "sceKernelDlsym", Kernel}, {592, "sceKernelGetModuleListInternal", Kernel}, {593, "sceKernelGetModuleInfo", Kernel}, {594, "dynlib_load_prx", None}, {595, "dynlib_unload_prx", None},
    {598, "dynlib_get_proc_param", None, process_parameters}, {599, "dynlib_process_needed_and_relocate", None, nothing_to_do}, {608, "dynlib_get_info_ex", None, module_information},
    {612, "__sys_get_proc_type_info", Posix}, {628, "mmap_dmem", None}, {674, "virtual_query_all", None},
};

constexpr bool in_order() {
    for (size_t i = 1; i < std::size(kCalls); ++i) if (kCalls[i - 1].number >= kCalls[i].number) return false;
    return true;
}
static_assert(in_order());

}  // namespace

const SystemCall* system_call_of(uint64_t number) {
    const auto* const place = std::lower_bound(std::begin(kCalls), std::end(kCalls), number, [](const SystemCall& s, uint64_t wanted) { return s.number < wanted; });
    return place != std::end(kCalls) && place->number == number ? place : nullptr;
}

}  // namespace nue::legacy::ps4::system::process
