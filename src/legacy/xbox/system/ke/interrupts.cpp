// Interrupt objects and DPCs: the title's routines for its chips. They run when the processor lets them in (bridge/processor.hpp).
#include "hal/interrupts.hpp"
#include "ke/ke.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::ke {
namespace {
// `vector` and `level` are what HalGetInterruptVector said. DispatchCode stays empty: on the console it is a piece of code that the kernel copies there and nobody reads.
void KeInitializeInterrupt(X86Context& ctx, Guest<KInterrupt> interrupt, uint32_t routine, uint32_t context, uint32_t vector, uint8_t level, uint32_t mode, uint8_t share) {
    KInterrupt& i = *Kernel::of(ctx).ptr(interrupt);
    i = {};
    i.ServiceRoutine = routine;
    i.ServiceContext = context;
    i.BusInterruptLevel = vector - hal::kFirstVector;
    i.Irql = level;
    i.Mode = uint8_t(mode);
    i.ShareVector = share;
}
uint8_t KeConnectInterrupt(X86Context& ctx, Guest<KInterrupt> interrupt) {
    Kernel& k = Kernel::of(ctx);
    KInterrupt& i = *k.ptr(interrupt);
    if (i.Connected) return 0;
    if (!k.state<hal::InterruptLines>().connect(k.processor(), i.BusInterruptLevel, interrupt.address)) {
        k.bridge.log("xboxkrnl: interrupt line " + std::to_string(i.BusInterruptLevel) + " has a routine already, or does not exist");
        return 0;
    }
    i.Connected = 1;
    return 1;
}
uint8_t KeDisconnectInterrupt(X86Context& ctx, Guest<KInterrupt> interrupt) {
    Kernel& k = Kernel::of(ctx);
    KInterrupt& i = *k.ptr(interrupt);
    if (!std::exchange(i.Connected, uint8_t(0))) return 0;
    k.state<hal::InterruptLines>().disconnect(k.processor(), i.BusInterruptLevel);
    return 1;
}
// Calls a routine that the interrupt cannot interrupt.
uint8_t KeSynchronizeExecution(X86Context& ctx, Guest<KInterrupt> interrupt, uint32_t routine, uint32_t context) {
    Kernel& k = Kernel::of(ctx);
    Processor& p = k.processor();
    const uint8_t before = p.raise_irql(std::max(p.irql(), uint8_t(k.ptr(interrupt)->Irql)));
    const uint8_t result = uint8_t(x86::call_guest(ctx, routine, {context}));
    p.lower_irql(before);
    return result;
}

void KeInitializeDpc(X86Context& ctx, Guest<KDpc> dpc, uint32_t routine, uint32_t context) {
    Kernel& k = Kernel::of(ctx);
    k.processor().remove_dpc(dpc.address);                          // one that waits at this address already
    KDpc& d = *k.ptr(dpc);
    d.Type = kDpcObject;
    d.Inserted = 0;
    d.DeferredRoutine = routine;
    d.DeferredContext = context;
}
uint8_t KeInsertQueueDpc(X86Context& ctx, Guest<KDpc> dpc, uint32_t argument1, uint32_t argument2) {
    Kernel& k = Kernel::of(ctx);
    const bool there = k.processor().queue_dpc(dpc.address, argument1, argument2);
    k.processor().reschedule();                                     // it ran at once if the IRQL was low, and may have set something
    return there;
}
uint8_t KeRemoveQueueDpc(X86Context& ctx, Guest<KDpc> dpc) { return Kernel::of(ctx).processor().remove_dpc(dpc.address); }
uint32_t KeIsExecutingDpc(X86Context& ctx) { return Kernel::of(ctx).ptr<Kpcr>(ctx.fs_base)->DpcRoutineActive; }
}  // namespace

void add_interrupts(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeInterrupt);
    NUE_XBOX_EXPORT(e, KeConnectInterrupt);
    NUE_XBOX_EXPORT(e, KeDisconnectInterrupt);
    NUE_XBOX_EXPORT(e, KeSynchronizeExecution);
    NUE_XBOX_EXPORT(e, KeInitializeDpc);
    NUE_XBOX_EXPORT(e, KeInsertQueueDpc);
    NUE_XBOX_EXPORT(e, KeRemoveQueueDpc);
    NUE_XBOX_EXPORT(e, KeIsExecutingDpc);
}

}  // namespace nue::legacy::xbox::system::ke
