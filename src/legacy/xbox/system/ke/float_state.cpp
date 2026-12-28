// KeSaveFloatingPointState and KeRestoreFloatingPointState: what a DPC calls around code that computes with floating point. Here the registers of whoever was interrupted are put
// back in any case (Processor::call_in_interrupt), so what is left to do is what the routine itself sees: the control words, and an empty unit in between.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
struct KFloatingSave { uint32_t ControlWord, StatusWord, ErrorOffset, ErrorSelector, DataOffset, DataSelector, Cr0NpxState, Spare1; };
static_assert(sizeof(KFloatingSave) == 32);
constexpr uint16_t kControlWord = 0x027F;                           // of a new thread
constexpr uint32_t kMxcsr = 0x1F80;

NtStatus KeSaveFloatingPointState(X86Context& ctx, Guest<KFloatingSave> out) {
    KFloatingSave& s = *Kernel::of(ctx).ptr(out);
    s = {};
    s.ControlWord = ctx.fcw;
    s.StatusWord = uint32_t(ctx.fsw) | uint32_t(ctx.ftop) << 11;
    s.Spare1 = ctx.mxcsr;
    ctx.fcw = kControlWord;
    ctx.fsw = 0;
    ctx.ftop = 0;
    ctx.fempty = 0xFF;
    ctx.fint = 0;
    ctx.fmmx = 0;
    x86::x86_ldmxcsr(ctx, kMxcsr);                                  // also the host's: SSE instructions are its own
    return kStatusSuccess;
}
NtStatus KeRestoreFloatingPointState(X86Context& ctx, Guest<KFloatingSave> in) {
    const KFloatingSave& s = *Kernel::of(ctx).ptr(in);
    ctx.fcw = uint16_t(s.ControlWord);
    ctx.fsw = uint16_t(s.StatusWord & ~0x3800u);
    ctx.ftop = uint8_t(s.StatusWord >> 11 & 7);
    ctx.fempty = 0xFF;
    ctx.fint = 0;
    ctx.fmmx = 0;
    x86::x86_ldmxcsr(ctx, s.Spare1);
    return kStatusSuccess;
}
}  // namespace

void add_float_state(Exports& e) {
    NUE_XBOX_EXPORT(e, KeSaveFloatingPointState);
    NUE_XBOX_EXPORT(e, KeRestoreFloatingPointState);
}

}  // namespace nue::legacy::xbox::system::ke
