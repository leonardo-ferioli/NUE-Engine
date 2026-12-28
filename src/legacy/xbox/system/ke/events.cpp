// Events, by address and by handle.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
void KeInitializeEvent(X86Context& ctx, Guest<KEvent> event, uint32_t type, uint8_t state) {
    fill_header(Kernel::of(ctx), event.address, uint8_t(type), sizeof(KEvent), state ? 1 : 0);
}
int32_t KeSetEvent(X86Context& ctx, Guest<KEvent> event, int32_t increment, uint8_t wait) {
    Kernel& k = Kernel::of(ctx);
    const int32_t before = k.dispatcher.set_event(event.address, increment);
    after_signal(k, wait);
    return before;
}
int32_t KePulseEvent(X86Context& ctx, Guest<KEvent> event, int32_t increment, uint8_t wait) {
    Kernel& k = Kernel::of(ctx);
    const int32_t before = k.dispatcher.pulse_event(event.address, increment);
    after_signal(k, wait);
    return before;
}
int32_t KeResetEvent(X86Context& ctx, Guest<KEvent> event) { return Kernel::of(ctx).dispatcher.reset_event(event.address); }
// For locks: whoever waited first has the event now, and who gives it away learns which thread that is.
void KeSetEventBoostPriority(X86Context& ctx, Guest<KEvent> event, Guest<uint32_t> thread) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t first = k.dispatcher.set_event_for_first(event.address);
    if (first && thread) *k.ptr(thread) = first;
    k.processor().reschedule();
}

NtStatus NtCreateEvent(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes, uint32_t type, uint8_t state) {
    Kernel& k = Kernel::of(ctx);
    if (type != kNotificationEvent && type != kSynchronizationEvent) return kStatusInvalidParameter;
    return make_object(k, ObjectType::Event, sizeof(KEvent), attributes, handle, [&](uint32_t body) { fill_header(k, body, uint8_t(type), sizeof(KEvent), state ? 1 : 0); });
}
NtStatus NtSetEvent(X86Context& ctx, uint32_t handle, Guest<int32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const Held event(k, handle, ObjectType::Event);
    if (event.status != kStatusSuccess) return event.status;
    const int32_t before = k.dispatcher.set_event(event.body, 1);
    if (previous) *k.ptr(previous) = before;
    k.processor().reschedule();
    return kStatusSuccess;
}
NtStatus NtPulseEvent(X86Context& ctx, uint32_t handle, Guest<int32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const Held event(k, handle, ObjectType::Event);
    if (event.status != kStatusSuccess) return event.status;
    const int32_t before = k.dispatcher.pulse_event(event.body, 1);
    if (previous) *k.ptr(previous) = before;
    k.processor().reschedule();
    return kStatusSuccess;
}
NtStatus NtClearEvent(X86Context& ctx, uint32_t handle) {
    Kernel& k = Kernel::of(ctx);
    const Held event(k, handle, ObjectType::Event);
    if (event.status == kStatusSuccess) k.dispatcher.reset_event(event.body);
    return event.status;
}
struct EventBasicInformation { uint32_t EventType; int32_t EventState; };
NtStatus NtQueryEvent(X86Context& ctx, uint32_t handle, Guest<EventBasicInformation> out) {
    Kernel& k = Kernel::of(ctx);
    const Held event(k, handle, ObjectType::Event);
    if (event.status != kStatusSuccess) return event.status;
    const DispatcherHeader& h = *k.ptr<DispatcherHeader>(event.body);
    *k.ptr(out) = {h.Type, h.SignalState};
    return kStatusSuccess;
}
}  // namespace

void add_events(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeEvent);
    NUE_XBOX_EXPORT(e, KeSetEvent);
    NUE_XBOX_EXPORT(e, KePulseEvent);
    NUE_XBOX_EXPORT(e, KeResetEvent);
    NUE_XBOX_EXPORT(e, KeSetEventBoostPriority);
    NUE_XBOX_EXPORT(e, NtCreateEvent);
    NUE_XBOX_EXPORT(e, NtSetEvent);
    NUE_XBOX_EXPORT(e, NtPulseEvent);
    NUE_XBOX_EXPORT(e, NtClearEvent);
    NUE_XBOX_EXPORT(e, NtQueryEvent);
}

}  // namespace nue::legacy::xbox::system::ke
