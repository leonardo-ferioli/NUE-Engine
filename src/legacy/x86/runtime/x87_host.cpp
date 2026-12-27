// ldmxcsr on the host.
//
// SSE instructions of the guest are the host's own, and they round and flush as MXCSR says, so its rounding field and its flush-to-zero bit go into the host's register:
// MXCSR on x86-64, FPCR on arm64. Exceptions stay masked there. The x87 helpers look at ctx.mxcsr where the host's mode would show in a result.
//
// Host functions that the guest calls run in the guest's mode. The default is not put back around them: the C and C++ libraries and the kernel's exports take the
// mode as they find it, what a title sets is flush-to-zero, which only touches numbers below 2^-126, and two writes of the register for every call of an import would
// cost more than the import. A host function that needs the default asks for it with x86_host_float(0x1F80) and puts ctx.mxcsr back.
//
// arm64: flush-to-zero also takes denormal operands to be 0, and decides before rounding. The Pentium III flushes results only, after rounding.
#include "nue_legacy/x86/x87.h"

namespace nue::legacy::x86 {

void x86_host_float(uint32_t mxcsr) {
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(0x1F80u | (mxcsr & 0xE000u));
#elif defined(__aarch64__) || defined(_M_ARM64)
    uint64_t v;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(v));
    static constexpr uint64_t kModes[4] = {0, 2, 1, 3};                    // nearest, down, up, to zero
    v = (v & ~(uint64_t(7) << 22)) | kModes[mxcsr >> 13 & 3] << 22 | uint64_t(mxcsr >> 15 & 1) << 24;
    __asm__ __volatile__("msr fpcr, %0" : : "r"(v));
#else
#error "legacy_x86: no way to set the rounding of this processor"
#endif
}

void x86_ldmxcsr(X86Context& ctx, uint32_t value) {
    ctx.mxcsr = value & 0xFFBF;                                             // the processor raises a fault for the other bits
    x86_host_float(ctx.mxcsr);
}

}  // namespace nue::legacy::x86
