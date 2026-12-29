// Critical sections: 28 bytes of the title, which begin with an event. LockCount is -1 when the section is free, and one more for every thread that is in it, every time that it
// entered again, and every one that waits. One processor: counting needs no lock.
#include "ke/ke.hpp"
#include "rtl/rtl.hpp"

namespace nue::legacy::xbox::system::rtl {
namespace {

uint32_t self(Kernel& k) { return k.processor().current().kthread; }

void RtlInitializeCriticalSection(X86Context& ctx, Guest<RtlCriticalSection> section) {
    Kernel& k = Kernel::of(ctx);
    RtlCriticalSection& s = *k.ptr(section);
    ke::fill_header(k, ke::plain(section.address), kSynchronizationEvent, sizeof(KEvent), 0);
    s.LockCount = -1;
    s.RecursionCount = 0;
    s.OwningThread = 0;
}

void RtlEnterCriticalSection(X86Context& ctx, Guest<RtlCriticalSection> section) {
    Kernel& k = Kernel::of(ctx);
    RtlCriticalSection& s = *k.ptr(section);
    const uint32_t me = self(k), event = ke::plain(section.address);
    if (++s.LockCount > 0) {
        if (s.OwningThread == me) { ++s.RecursionCount; return; }
        // A section that the title only set to "free" in its data has no event yet; as zeros it would be one that lets everybody through.
        if (!s.Event.WaitListHead.Flink) ke::fill_header(k, event, kSynchronizationEvent, sizeof(KEvent), 0);
        k.dispatcher.wait(event, false, nullptr, WaitMode::Kernel);
    }
    s.OwningThread = me;
    s.RecursionCount = 1;
}
uint8_t RtlTryEnterCriticalSection(X86Context& ctx, Guest<RtlCriticalSection> section) {
    Kernel& k = Kernel::of(ctx);
    RtlCriticalSection& s = *k.ptr(section);
    const uint32_t me = self(k);
    if (s.LockCount >= 0 && s.OwningThread != me) return 0;
    if (++s.LockCount == 0) { s.OwningThread = me; s.RecursionCount = 1; }
    else ++s.RecursionCount;
    return 1;
}
// Who waits longest has the section next: the event is set once and one thread takes it. Between the two nobody owns the section, and it is not free either.
void RtlLeaveCriticalSection(X86Context& ctx, Guest<RtlCriticalSection> section) {
    Kernel& k = Kernel::of(ctx);
    RtlCriticalSection& s = *k.ptr(section);
    if (--s.RecursionCount) { --s.LockCount; return; }
    s.OwningThread = 0;
    if (--s.LockCount < 0) return;
    k.dispatcher.set_event(ke::plain(section.address), 1);
    k.processor().reschedule();
}

// With a critical region around the section, so that no APC of the kernel stops a thread inside. As on the console every entry begins a region and only the last exit ends one:
// a thread that enters twice stays in a region.
void region(X86Context& ctx, uint32_t ordinal) { x86::call_guest(ctx, Kernel::of(ctx).bridge.exports().address(ordinal), {}); }
void RtlEnterCriticalSectionAndRegion(X86Context& ctx, Guest<RtlCriticalSection> section) {
    constexpr uint32_t kEnter = loader::ordinal_of("KeEnterCriticalRegion");
    region(ctx, kEnter);
    RtlEnterCriticalSection(ctx, section);
}
void RtlLeaveCriticalSectionAndRegion(X86Context& ctx, Guest<RtlCriticalSection> section) {
    constexpr uint32_t kLeave = loader::ordinal_of("KeLeaveCriticalRegion");
    const bool last = Kernel::of(ctx).ptr(section)->RecursionCount == 1;
    RtlLeaveCriticalSection(ctx, section);
    if (last) region(ctx, kLeave);
}
}  // namespace

void add_critical_sections(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlInitializeCriticalSection);
    NUE_XBOX_EXPORT(e, RtlEnterCriticalSection);
    NUE_XBOX_EXPORT(e, RtlTryEnterCriticalSection);
    NUE_XBOX_EXPORT(e, RtlLeaveCriticalSection);
    NUE_XBOX_EXPORT(e, RtlEnterCriticalSectionAndRegion);
    NUE_XBOX_EXPORT(e, RtlLeaveCriticalSectionAndRegion);
}

}  // namespace nue::legacy::xbox::system::rtl
