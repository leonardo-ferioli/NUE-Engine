#include "seh/seh.hpp"

namespace nue::legacy::xbox::system {

void add_seh(Kernel& k) {
    using namespace seh;
    Exports& e = k.bridge.exports();
    Handlers& own = k.state<Handlers>();
    own.exception = e.callback(&x86::host_function<&nested_exception, x86::Convention::Cdecl>, "the kernel's frame around a handler");
    own.unwind = e.callback(&x86::host_function<&nested_unwind, x86::Convention::Cdecl>, "the kernel's frame around a handler that unwinds");
    k.bridge.on_exception = [](X86Context& ctx, uint32_t address, uint32_t status) { seh::fault(ctx, address, status); };

    NUE_XBOX_EXPORT(e, ExRaiseException);
    NUE_XBOX_EXPORT(e, ExRaiseStatus);
    NUE_XBOX_EXPORT(e, RtlRaiseException);
    NUE_XBOX_EXPORT(e, RtlRaiseStatus);
    NUE_XBOX_EXPORT(e, RtlUnwind);
    NUE_XBOX_EXPORT(e, RtlCaptureContext);
    NUE_XBOX_EXPORT(e, RtlWalkFrameChain);
    NUE_XBOX_EXPORT(e, RtlCaptureStackBackTrace);
    NUE_XBOX_EXPORT(e, RtlGetCallersAddress);
    NUE_XBOX_EXPORT(e, KeBugCheck);
    NUE_XBOX_EXPORT(e, KeBugCheckEx);
    NUE_XBOX_EXPORT(e, RtlRip);
    NUE_XBOX_EXPORT(e, RtlAssert);
}

}  // namespace nue::legacy::xbox::system
