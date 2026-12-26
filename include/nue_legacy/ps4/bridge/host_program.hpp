// What the program that links the generated code gives it. Once, in one .cpp file of the host program, after including the generated headers:
//
//   #include "eboot.h"
//   #include "nue_legacy/ps4/bridge/host_program.hpp"
//   NUE_PS4_HOST_PROGRAM()
#pragma once
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/x64/runtime.hpp"

namespace nue::legacy::ps4 {
[[noreturn]] void trap(X64Context& c, uint64_t address, const char* why);               // stops the title with the place and the registers (x64::fatal)
[[noreturn]] void unhandled(X64Context& c, uint32_t code, const char* type, const char* why);
}  // namespace nue::legacy::ps4

#define NUE_PS4_HOST_PROGRAM()                                                                                                                          \
    void x64_call(X64Context& c, uint64_t target) { ::nue::legacy::x64::call(c, target); }                                                              \
    void x64_trap(X64Context& c, uint64_t address, const char* why) { ::nue::legacy::ps4::trap(c, address, why); }                                      \
    void x64_cpuid(X64Context& c) { ::nue::legacy::x64::cpuid_jaguar(c); }                                                                               \
    uint64_t x64_rdtsc() { return ::nue::legacy::ps4::services().tsc(); }                                                                               \
    void x64_syscall(X64Context& c) { ::nue::legacy::ps4::services().system_call(c); }                                                                  \
    void x64_unhandled(X64Context& c, uint32_t code, const char* type, const char* why) { ::nue::legacy::ps4::unhandled(c, code, type, why); }
