// What an exception leaves in the program's OSContext, and what it takes out of the registers again.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {
namespace {
uint32_t condition(const ppc::PPCContext750& c) {
    return c.cr0.get() << 28 | c.cr1.get() << 24 | c.cr2.get() << 20 | c.cr3.get() << 16 | c.cr4.get() << 12 | c.cr5.get() << 8 | c.cr6.get() << 4 | c.cr7.get();
}
}  // namespace

// The vectors store everything but the floating-point registers, which the SDK leaves in the processor until another thread wants them; here they are kept in take().
// Nobody knows the address of the instruction that comes next: LR stands for it. The bridge never reads these again. Programs do, to print them.
void GuestImpl::write_context(uint32_t context) {
    uint8_t* const c = ram_.at(context, kContextBytes);
    if (!c) {
        if (contexts_.first(context)) DOL_BRIDGE_LOG(NUE_LOG_ERROR, "the current context of the program is at %08x, where no memory is", context);
        return;
    }
    const auto put = [c](uint32_t offset, uint32_t value) { ppc::to_be<uint32_t>(c + offset, value); };
    for (uint32_t r = 0; r < 32; ++r) put(4 * r, ctx_.r[r].u32);
    put(kContextCr, condition(ctx_));
    put(kContextLr, uint32_t(ctx_.lr));
    put(kContextCtr, ctx_.ctr.u32);
    put(kContextXer, ctx_.xer.get());
    put(kContextSrr0, uint32_t(ctx_.lr));
    put(kContextSrr1, ctx_.msr & kBroughtByRfi);
    for (uint32_t q = 1; q < 8; ++q) put(kContextGqr + 4 * q, ctx_.gqr[q]);
    ppc::to_be<uint16_t>(c + kContextState, uint16_t(ppc::from_be<uint16_t>(c + kContextState) | kStateException));
}

void GuestImpl::close_context(uint32_t context) {
    if (uint8_t* const c = ram_.at(context, kContextBytes)) ppc::to_be<uint16_t>(c + kContextState, uint16_t(ppc::from_be<uint16_t>(c + kContextState) & ~kStateException));
}

// The registers of the interrupted code. The rest of the context belongs to the machine: SPRGs, HID2, the pipe, the counters of the hooks.
void GuestImpl::put_back(const ppc::PPCContext750& before) {
    for (uint32_t n = 0; n < 32; ++n) {
        ctx_.r[n] = before.r[n];
        ctx_.f[n] = before.f[n];
    }
    ctx_.lr = before.lr;
    ctx_.ctr = before.ctr;
    ctx_.xer = before.xer;
    ctx_.cr0 = before.cr0;
    ctx_.cr1 = before.cr1;
    ctx_.cr2 = before.cr2;
    ctx_.cr3 = before.cr3;
    ctx_.cr4 = before.cr4;
    ctx_.cr5 = before.cr5;
    ctx_.cr6 = before.cr6;
    ctx_.cr7 = before.cr7;
    for (uint32_t q = 0; q < 8; ++q) ctx_.gqr[q] = before.gqr[q];
    ctx_.target = before.target;
    ctx_.msr = before.msr;
    ctx_.fpscr = before.fpscr;
    ppc::PPCFPSCRRegister::setcsr(ctx_.fpscr.csr);
    ctx_.reserved_bytes = 0;                                    // an exception loses the reservation
}

}  // namespace nue::legacy::dol::bridge
