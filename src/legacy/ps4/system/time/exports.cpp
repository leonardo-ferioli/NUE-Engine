// system/time: clocks and sleeping. The first part of the layer, and the shape of the others: functions with their real names and the console's types, a table, add_<part>.
// Package ps4-kernel-process adds the calendar (libSceRtc, sceKernelConvertUtcToLocaltime, gettimeofday with a zone).
#include "module.hpp"

#include "nue/core.h"

#include <iterator>

namespace nue::legacy::ps4::system {
namespace {

struct Timespec { int64_t seconds, nanoseconds; };
struct Timeval { int64_t seconds, microseconds; };

int64_t g_start = 0;                                   // nue_time_ns() when the layer was made: the start of the title's process
uint64_t frequency() { return system_configuration().neo ? 2'133'000'000ull : 1'594'000'000ull; }

uint64_t process_time_us() { return uint64_t(nue_time_ns() - g_start) / 1000; }
uint64_t tsc() {
    const uint64_t ns = uint64_t(nue_time_ns() - g_start), f = frequency();
    return ns / 1'000'000'000 * f + ns % 1'000'000'000 * f / 1'000'000'000;
}
void sleep_until_us(uint64_t us) { nue_sleep_until_ns(g_start + int64_t(us) * 1000, NUE_SLEEP_PRECISE); }

uint64_t sceKernelGetProcessTime() { return process_time_us(); }
uint64_t sceKernelGetProcessTimeCounter() { return tsc(); }
uint64_t sceKernelGetProcessTimeCounterFrequency() { return frequency(); }
uint64_t sceKernelReadTsc() { return tsc(); }
uint64_t sceKernelGetTscFrequency() { return frequency(); }

int32_t sceKernelUsleep(uint32_t microseconds) {
    if (microseconds == 0) nue_thread_yield();
    else nue_sleep_ns(int64_t(microseconds) * 1000, microseconds < 20'000 ? NUE_SLEEP_PRECISE : NUE_SLEEP_COARSE);
    return 0;
}
uint32_t sceKernelSleep(uint32_t seconds) { nue_sleep_ns(int64_t(seconds) * 1'000'000'000, NUE_SLEEP_COARSE); return 0; }
int32_t sceKernelNanosleep(const Timespec* wanted, Timespec* left) {
    if (!wanted) return kernel_error(kEFAULT);
    if (wanted->seconds < 0 || wanted->nanoseconds < 0 || wanted->nanoseconds >= 1'000'000'000) return kernel_error(kEINVAL);
    nue_sleep_ns(wanted->seconds * 1'000'000'000 + wanted->nanoseconds, NUE_SLEEP_PRECISE);
    if (left) *left = {0, 0};
    return 0;
}

// FreeBSD's clocks: realtime and its fast and precise forms; everything else counts from the start of the machine.
bool clock_ns(int32_t id, int64_t& out) {
    switch (id) {
    case 0: case 9: case 10: out = nue_time_unix_ms() * 1'000'000 + nue_time_ns() % 1'000'000; return true;            // below a millisecond only the order is right
    case 13: out = nue_time_unix_ms() / 1000 * 1'000'000'000; return true;
    case 4: case 5: case 7: case 8: case 11: case 12: out = nue_time_ns(); return true;
    case 1: case 2: case 14: case 15: out = nue_time_ns() - g_start; return true;                                       // processor time: as if it always ran
    default: return false;
    }
}
int32_t sceKernelClockGettime(int32_t id, Timespec* out) {
    int64_t ns;
    if (!out) return kernel_error(kEFAULT);
    if (!clock_ns(id, ns)) return kernel_error(kEINVAL);
    *out = {ns / 1'000'000'000, ns % 1'000'000'000};
    return 0;
}
int32_t sceKernelClockGetres(int32_t id, Timespec* out) {
    int64_t ns;
    if (!clock_ns(id, ns)) return kernel_error(kEINVAL);
    if (out) *out = {0, 100};
    return 0;
}
int32_t sceKernelGettimeofday(Timeval* out) {
    if (!out) return kernel_error(kEFAULT);
    const int64_t ms = nue_time_unix_ms();
    *out = {ms / 1000, ms % 1000 * 1000};
    return 0;
}

// The same with their POSIX names: -1, and errno.
int32_t posix(int32_t result) { return result ? posix_error(result - kernel_error(0)) : 0; }
int32_t clock_gettime(int32_t id, Timespec* out) { return posix(sceKernelClockGettime(id, out)); }
int32_t clock_getres(int32_t id, Timespec* out) { return posix(sceKernelClockGetres(id, out)); }
int32_t nanosleep(const Timespec* wanted, Timespec* left) { return posix(sceKernelNanosleep(wanted, left)); }
int32_t usleep(uint32_t microseconds) { return sceKernelUsleep(microseconds); }
uint32_t sleep(uint32_t seconds) { return sceKernelSleep(seconds); }

const Export kKernel[] = {
    NUE_PS4_EXPORT(sceKernelGetProcessTime), NUE_PS4_EXPORT(sceKernelGetProcessTimeCounter), NUE_PS4_EXPORT(sceKernelGetProcessTimeCounterFrequency), NUE_PS4_EXPORT(sceKernelReadTsc),
    NUE_PS4_EXPORT(sceKernelGetTscFrequency), NUE_PS4_EXPORT(sceKernelUsleep), NUE_PS4_EXPORT(sceKernelSleep), NUE_PS4_EXPORT(sceKernelNanosleep), NUE_PS4_EXPORT(sceKernelGettimeofday),
    NUE_PS4_EXPORT_NOTE(sceKernelClockGettime, "processor time counts as if the thread always ran"), NUE_PS4_EXPORT(sceKernelClockGetres),
    NUE_PS4_EXPORT(clock_gettime), NUE_PS4_EXPORT(clock_getres), NUE_PS4_EXPORT(nanosleep), NUE_PS4_EXPORT(usleep), NUE_PS4_EXPORT(sleep),
};
const Export kPosix[] = {NUE_PS4_EXPORT(clock_gettime), NUE_PS4_EXPORT(clock_getres), NUE_PS4_EXPORT(nanosleep), NUE_PS4_EXPORT(usleep), NUE_PS4_EXPORT(sleep)};

}  // namespace

void add_time(Services& s) {
    if (!g_start) g_start = nue_time_ns();
    add_library("libkernel", "libkernel", kKernel, std::size(kKernel));
    add_library("libScePosix", "libkernel", kPosix, std::size(kPosix));
    s.process_time_us = &process_time_us;
    s.tsc = &tsc;
    s.sleep_until_us = &sleep_until_us;
}

}  // namespace nue::legacy::ps4::system
