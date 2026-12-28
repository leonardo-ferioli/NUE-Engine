// The functions that tell the time, or let it pass. The variables that count it (KeTickCount, KeSystemTime) are ex/time.cpp's.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
uint64_t KeQueryInterruptTime(X86Context& ctx) { return Kernel::of(ctx).interrupt_time(); }
void KeQuerySystemTime(X86Context& ctx, Guest<uint64_t> time) {
    Kernel& k = Kernel::of(ctx);
    *k.ptr(time) = k.system_time();
}
// The power management timer, 3.375 MHz. The time stamp counter is another one.
uint64_t KeQueryPerformanceCounter(X86Context& ctx) { return Kernel::of(ctx).bridge.acpi(); }
uint64_t KeQueryPerformanceFrequency() { return 3'375'000; }

// A loop of the title that counts: interrupts come in, and a thread of higher priority may take the processor.
void KeStallExecutionProcessor(X86Context& ctx, uint32_t microseconds) {
    Processor& p = Kernel::of(ctx).processor();
    const uint64_t until = p.now() + uint64_t(microseconds) * 1000;
    while (p.now() < until) p.safe_point(ctx);
}

// The console also writes the date to its clock chip, which goes on while it is off. Here the date is the host's again the next time.
NtStatus NtSetSystemTime(X86Context& ctx, Guest<int64_t> time, Guest<int64_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const int64_t to = *k.ptr(time), high = to >> 32;
    if (high <= 0 || high > 0x20000000) return kStatusInvalidParameter;
    const uint64_t before = k.system_time();
    k.system_time_at_start = uint64_t(to) - k.interrupt_time();
    constexpr uint32_t kSystemTime = loader::ordinal_of("KeSystemTime");
    KSystemTime& shown = *k.variable<KSystemTime>(kSystemTime);     // it shows whole milliseconds, as from its next tick on
    const uint64_t now = k.system_time_at_start + k.interrupt_time() / 10'000 * 10'000;
    shown.High2Time = int32_t(now >> 32);
    shown.LowPart = uint32_t(now);
    shown.High1Time = int32_t(now >> 32);
    if (previous) *k.ptr(previous) = int64_t(before);
    k.dispatcher.date_changed();
    k.processor().reschedule();
    return kStatusSuccess;
}
}  // namespace

void add_time_calls(Exports& e) {
    NUE_XBOX_EXPORT(e, KeQueryInterruptTime);
    NUE_XBOX_EXPORT(e, KeQuerySystemTime);
    NUE_XBOX_EXPORT(e, KeQueryPerformanceCounter);
    NUE_XBOX_EXPORT(e, KeQueryPerformanceFrequency);
    NUE_XBOX_EXPORT(e, KeStallExecutionProcessor);
    NUE_XBOX_EXPORT(e, NtSetSystemTime);
}

}  // namespace nue::legacy::xbox::system::ke
