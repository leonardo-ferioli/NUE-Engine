// The interrupt request level. At 2 and above no other thread runs, and DPCs wait; at the level of an interrupt line and above that line waits too.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
uint8_t raise_to(X86Context& ctx, uint8_t level) {
    Kernel& k = Kernel::of(ctx);
    if (level < k.processor().irql()) k.log_once("xboxkrnl: the IRQL is raised from " + std::to_string(k.processor().irql()) + " to " + std::to_string(level));      // the console stops here
    return k.processor().raise_irql(level);
}
uint8_t KeGetCurrentIrql(X86Context& ctx) { return Kernel::of(ctx).processor().irql(); }
uint8_t KfRaiseIrql(X86Context& ctx, uint8_t level) { return raise_to(ctx, level); }
uint8_t KeRaiseIrqlToDpcLevel(X86Context& ctx) { return raise_to(ctx, kDpcLevel); }
uint8_t KeRaiseIrqlToSynchLevel(X86Context& ctx) { return raise_to(ctx, kSynchLevel); }
void KfLowerIrql(X86Context& ctx, uint8_t level) { Kernel::of(ctx).processor().lower_irql(level); }
// The end of what the console's kernel does with its threads: the best of them runs, and the IRQL goes back.
void KiUnlockDispatcherDatabase(X86Context& ctx, uint8_t level) { Kernel::of(ctx).processor().lower_irql(level); }
}  // namespace

void add_levels(Exports& e) {
    NUE_XBOX_EXPORT(e, KeGetCurrentIrql);
    NUE_XBOX_EXPORT(e, KfRaiseIrql);
    NUE_XBOX_EXPORT(e, KeRaiseIrqlToDpcLevel);
    NUE_XBOX_EXPORT(e, KeRaiseIrqlToSynchLevel);
    NUE_XBOX_EXPORT(e, KfLowerIrql);
    NUE_XBOX_EXPORT(e, KiUnlockDispatcherDatabase);
}

}  // namespace nue::legacy::xbox::system::ke
