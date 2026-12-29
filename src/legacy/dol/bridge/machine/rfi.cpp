// The return from an exception. The machine calls handlers itself, so what is left of rfi in a program is its other use: a jump that also changes MSR, as in the SDK's
// RealMode, which runs a function with translation off, and in that function's own end.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {

void GuestImpl::rfi() {
    const uint32_t back = uint32_t(ctx_.lr);
    const bool returns = ctx_.srr0 == back;
    uint32_t to = ctx_.srr0 & ~3u;
    if (to < 0x18000000) to |= kMemory1;                        // a physical address: the functions are known by those of the program
    ctx_.msr = ((ctx_.msr & ~kBroughtByRfi) | (ctx_.srr1 & kBroughtByRfi)) & ~kPow;
    msr_changed();
    if (returns || to == (back & ~3u)) return;                  // the generated code returns behind this hook
    if (functions_.find(to) == functions_.miss()) hooks_.stop(ctx_, ppc::PPCStop::IndirectMiss, to, "the target of rfi");
    ppc::ppc_call(ctx_, base_, to);                             // and what follows its end follows this one
}

}  // namespace nue::legacy::dol::bridge
