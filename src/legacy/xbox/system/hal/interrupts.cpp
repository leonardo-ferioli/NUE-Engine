#include "hal/interrupts.hpp"
#include "hal/hal.hpp"

namespace nue::legacy::xbox::system::hal {

bool InterruptLines::connect(Processor& p, uint32_t line, uint32_t kinterrupt) {
    if (line >= kHighestLine || routines_[line]) return false;
    routines_[line] = kinterrupt;
    enable(p, line);
    return true;
}
void InterruptLines::disconnect(Processor& p, uint32_t line) {
    if (line >= kHighestLine) return;
    disable(p, line);
    routines_[line] = 0;
}
void InterruptLines::enable(Processor& p, uint32_t line) {
    if (line >= kHighestLine) return;
    open_ |= 1u << line;
    if (routines_[line]) p.connect(line, routines_[line]);              // a line that is asserted calls its routine now
}
void InterruptLines::disable(Processor& p, uint32_t line) {
    if (line >= kHighestLine) return;
    open_ &= ~(1u << line);
    if (routines_[line]) p.disconnect(line);
}

namespace {
uint32_t HalGetInterruptVector(X86Context& ctx, uint32_t line, Guest<uint8_t> level) {
    if (line > kHighestLine) return 0;
    if (level) *Kernel::of(ctx).ptr(level) = uint8_t(kHighestLine - line);
    return kFirstVector + line;
}

// The mode says whether the line counts while it is asserted or when it goes up. Here every line counts while it is asserted, which is how the chips of this console drive them.
void HalEnableSystemInterrupt(X86Context& ctx, uint32_t line, uint32_t) {
    Kernel& k = Kernel::of(ctx);
    k.state<InterruptLines>().enable(k.processor(), line);
}
void HalDisableSystemInterrupt(X86Context& ctx, uint32_t line) {
    Kernel& k = Kernel::of(ctx);
    k.state<InterruptLines>().disable(k.processor(), line);
}

// Levels 1 and 2 are the kernel's own interrupts: APCs and DPCs that wait. The processor gives out DPCs whenever the level falls below 2, and a user APC when its thread waits
// alertably, so a request has only to make it look now, and there is never one that could be taken back.
void HalRequestSoftwareInterrupt(X86Context& ctx, uint8_t level) {
    Processor& p = Kernel::of(ctx).processor();
    const uint8_t now = p.irql();
    if (level > now) p.lower_irql(now);
}
void HalClearSoftwareInterrupt(X86Context&, uint8_t) {}
}  // namespace

void add_interrupts(Exports& e) {
    NUE_XBOX_EXPORT(e, HalGetInterruptVector);
    NUE_XBOX_EXPORT(e, HalEnableSystemInterrupt);
    NUE_XBOX_EXPORT(e, HalDisableSystemInterrupt);
    NUE_XBOX_EXPORT(e, HalRequestSoftwareInterrupt);
    NUE_XBOX_EXPORT(e, HalClearSoftwareInterrupt);
}

}  // namespace nue::legacy::xbox::system::hal
