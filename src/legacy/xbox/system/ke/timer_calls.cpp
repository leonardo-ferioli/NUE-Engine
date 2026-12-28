// Timers by address. The work is in timers.cpp; those with a handle are in timer_objects.cpp.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {

void fill_timer(Kernel& k, uint32_t timer, uint32_t type) {
    *k.ptr<KTimer>(timer) = {};
    fill_header(k, timer, uint8_t(kNotificationTimer + (type & 1)), sizeof(KTimer), 0);
}

namespace {
void KeInitializeTimerEx(X86Context& ctx, Guest<KTimer> timer, uint32_t type) {
    Kernel& k = Kernel::of(ctx);
    k.dispatcher.cancel_timer(timer.address);                       // one that still runs at this address would write into the new one
    fill_timer(k, timer.address, type);
}
uint8_t KeSetTimerEx(X86Context& ctx, Guest<KTimer> timer, int64_t due, int32_t period, uint32_t dpc) {
    Kernel& k = Kernel::of(ctx);
    const bool was = k.dispatcher.set_timer(timer.address, due, period, dpc);
    k.processor().reschedule();                                     // it may have been due already
    return was;
}
uint8_t KeSetTimer(X86Context& ctx, Guest<KTimer> timer, int64_t due, uint32_t dpc) { return KeSetTimerEx(ctx, timer, due, 0, dpc); }
uint8_t KeCancelTimer(X86Context& ctx, Guest<KTimer> timer) { return Kernel::of(ctx).dispatcher.cancel_timer(timer.address); }
}  // namespace

void add_timers(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeTimerEx);
    NUE_XBOX_EXPORT(e, KeSetTimer);
    NUE_XBOX_EXPORT(e, KeSetTimerEx);
    NUE_XBOX_EXPORT(e, KeCancelTimer);
}

}  // namespace nue::legacy::xbox::system::ke
