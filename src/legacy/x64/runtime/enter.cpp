// The host calls the guest (nue_legacy/x64/runtime.hpp): arguments where the convention puts them, a return address the guest can see, the stack pointer restored.
#include "nue_legacy/x64/runtime.hpp"

namespace nue::legacy::x64 {
namespace {

void returned_too_far(X64Context&) { fatal("x64: guest code returned to the host's frame twice, or called the return address"); }

}  // namespace

uint64_t return_address() {
    static const uint64_t address = add_host(&returned_too_far, "return to the host");
    return address;
}

uint64_t enter(Abi abi, X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count) {
    static constexpr unsigned kWin64[4] = {RCX, RDX, R8, R9};
    static constexpr unsigned kSysV[6] = {RDI, RSI, RDX, RCX, R8, R9};
    const uint64_t saved = c.r[RSP], back = return_address();
    uint64_t frame = 0;                       // where the first stack argument goes; the return address sits 8 bytes below
    if (abi == Abi::Win64) {
        // the caller always leaves room for the four register arguments
        frame = (saved - 8 * uint64_t(count < 4 ? 4 : count)) & ~uint64_t(15);
        for (uint32_t i = 0; i < count; ++i) {
            if (i < 4) c.r[kWin64[i]] = arguments[i];
            else x64_store_plain<uint64_t>(frame + 8 * uint64_t(i), arguments[i]);
        }
    } else {
        // a leaf function keeps up to 128 bytes below its stack pointer without moving it: step over them
        const uint32_t on_stack = count > 6 ? count - 6 : 0;
        frame = (saved - 128 - 8 * uint64_t(on_stack)) & ~uint64_t(15);
        for (uint32_t i = 0; i < count; ++i) {
            if (i < 6) c.r[kSysV[i]] = arguments[i];
            else x64_store_plain<uint64_t>(frame + 8 * uint64_t(i - 6), arguments[i]);
        }
    }
    if (c.fcw == 0) c.fcw = abi == Abi::Win64 ? kFcwWin64 : kFcwSysV;
    x64_store_plain<uint64_t>(frame - 8, back);
    c.r[RSP] = frame - 8;
    call(c, target);
    c.r[RSP] = saved;
    return c.r[RAX];
}

void reset_context(Abi abi, X64Context& c, uint64_t stack_top) {
    c = X64Context{};
    c.mxcsr = abi == Abi::Win64 ? kMxcsrWin64 : kMxcsrPs4;
    c.fcw = abi == Abi::Win64 ? kFcwWin64 : kFcwSysV;
    c.r[RSP] = stack_top;
}

}  // namespace nue::legacy::x64
