// The run time of code recompiled from x86-64 (target nue::legacy_x64): what the generated functions and the console's bridge call that is not a console's own.
//
//   entering the guest        x64::enter(abi, c, target, arguments, count)          every call of the host into recompiled code goes through it
//   the processor             x64::cpuid_jaguar(c)                                  both consoles have the same one
//   leaving sideways          X64Resume, x64_nonlocal (x64_context.h)               landing pads, longjmp
//   Windows dialect           x64_call_guest, x64_cxx_throw, ...                    the names the Xbox One layer's host program uses (docs/LEGACY_XONE.md)
#pragma once
#include "nue_legacy/x64/dispatch.hpp"

namespace nue::legacy::x64 {

// Which calling convention the image was compiled for: where arguments go when the host calls the guest, which x87 control word a thread starts with, which
// registers a function may change. Windows: Xbox One. SysV: PlayStation 4.
enum class Abi : uint8_t { Win64, SysV };

inline constexpr uint32_t kMxcsrWin64 = 0x1F80, kMxcsrPs4 = 0x9FC0;
inline constexpr uint16_t kFcwWin64 = 0x027F, kFcwSysV = 0x037F;

// The address a guest function finds as its return address when the host called it: an address that stops the program if it is ever called or returned to twice.
uint64_t return_address();

// Calls `target` (a recompiled function or a host function) with integer arguments, as the convention places them: registers first, then the stack. Vector
// registers are already set by the caller. Uses the guest stack below its present top (below the red zone for SysV), leaves the stack pointer as it was, and
// returns rax. An exception of the title, a thread's end and X64Resume pass through it as C++ exceptions.
uint64_t enter(Abi abi, X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count);

// A zeroed context ready for the first function of a thread: mxcsr and fcw of the dialect, the stack pointer at `stack_top` (16-byte aligned by the caller).
void reset_context(Abi abi, X64Context& c, uint64_t stack_top);

// The processor both consoles have (AMD family 16h, "Jaguar"): what cpuid and xgetbv answer. The answer claims only what the recompiler translates:
// SSE to SSE4.2, SSE4A, AVX, F16C, BMI1, ABM, MOVBE, POPCNT, AES, PCLMULQDQ, CMPXCHG16B; neither AVX2 nor FMA.
void cpuid_jaguar(X64Context& c);

// The host's floating-point mode while guest code runs: rounding and flush-to-zero follow the control bits of c.mxcsr. ldmxcsr calls it, and whoever starts a guest
// thread (or lets a host thread enter the guest for the first time) before entering; HostFloatMode gives the host its own mode back.
void apply_mxcsr(uint32_t mxcsr);
class HostFloatMode {
public:
    HostFloatMode();                         // remembers the mode of this thread
    ~HostFloatMode();                        // and puts it back
    HostFloatMode(const HostFloatMode&) = delete;
    HostFloatMode& operator=(const HostFloatMode&) = delete;
private:
    uint64_t saved_;
};

// `module`: the generated code of an image that is loaded. The run time keeps them to answer what only it is asked: which image an address belongs to when it
// unwinds. module_at: null outside every registered image.
void register_module(const X64Module& module, uint64_t image_bytes);
const X64Module* module_at(uint64_t address);

}  // namespace nue::legacy::x64

// ---------------------------------------------------------------------------------------------------- Windows dialect: the names of the Xbox One contract
// The host program of an Xbox One title gives these to the layer (xone::set_guest_call, xone::set_exception_hooks). They are here so that NUE's own recompiler
// can stand where the outside tool stood; see docs/REQUESTS_X64.md.
uint64_t x64_call_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count);     // enter(Abi::Win64, ...), remembered for the unwinder
uint64_t x64_start_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count);    // the same for the first function of a thread or fiber
void x64_register(const X64Module& module);                                                            // x64::register_module, with the size from the PE header in memory
struct X64Caught { uint32_t code; uint64_t object, throw_info, image; };
void x64_cxx_throw(X64Context& c, uint64_t object, uint64_t throw_info);                               // _CxxThrowException: finds the handler, does not return
const X64Caught* x64_current_exception(X64Context& c);                                                 // of the innermost catch block that is running; null: none
void x64_host_types(uint64_t image, uint32_t size);                                                    // the layer's own C++ types, laid out as the compiler does
// RaiseException, for xone::set_raise_hook: asks the filters of the __except blocks. Returns only when one says that the program goes on where it was.
void x64_raise(X64Context& c, uint32_t code, uint32_t flags, uint32_t count, const uint64_t* arguments);
