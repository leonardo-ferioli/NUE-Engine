// Where recompiled code leaves the guest: each entry goes to the member that has the subject. ctx.host is the machine.
#include "guest_impl.hpp"
#include "nue_legacy/ppc/guest.hpp"

namespace nue::legacy::dol::bridge {
namespace {
using ppc::PPCContext750;
GuestImpl& of(PPCContext750& ctx) { return GuestImpl::of(ctx); }
}  // namespace

void set_hooks(ppc::PPCHooks<PPCContext750>& h) {
    h = ppc::PPCHooks<PPCContext750>::defaults();
    h.syscall = [](PPCContext750&, uint8_t*) {};                // the SDK uses sc as a barrier: its handler does nothing but sync
    h.timebase = [](PPCContext750& ctx) { return of(ctx).timebase(); };
    h.load = [](PPCContext750& ctx, uint8_t*, uint32_t address, uint32_t bytes) { return of(ctx).load(address, bytes); };
    h.store = [](PPCContext750& ctx, uint8_t*, uint32_t address, uint64_t value, uint32_t bytes) { of(ctx).store(address, value, bytes); };
    h.mfspr = [](PPCContext750& ctx, uint32_t number) { return of(ctx).mfspr(number); };
    h.mtspr = [](PPCContext750& ctx, uint32_t number, uint32_t value) { of(ctx).mtspr(number, value); };
    h.msr_changed = [](PPCContext750& ctx, uint8_t*, uint32_t) { of(ctx).msr_changed(); };
    h.rfi = [](PPCContext750& ctx, uint8_t*) { of(ctx).rfi(); };
    h.poll = [](PPCContext750& ctx, uint8_t*) { of(ctx).poll(); };
    h.trap = [](PPCContext750& ctx, uint32_t address) { of(ctx).trapped(address); };
    h.pipe_full = [](PPCContext750& ctx, uint8_t*) { of(ctx).pipe_full(); };
}

void GuestImpl::trapped(uint32_t address) {
    if (traps_.first(address)) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the program trapped at %08x (LR %08x): it goes on", address, uint32_t(ctx_.lr));
}

}  // namespace nue::legacy::dol::bridge
