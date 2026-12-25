// CPU state of code recompiled from x86-64, as the recompiler's own header declares it (`x64_context.h`, next to the generated code).
// A file that sees the generated code includes `x64_context.h` BEFORE any header of this layer: the declarations below are then left out, and the two must
// agree. NUE_XONE_CHECK_CONTEXT() (bridge.hpp) checks that at compile time; put it once in the host program.
#pragma once
#include <cstddef>
#include <cstdint>

#if !defined(X64_INLINE)      // x64_context.h defines it
union alignas(32) V256 {
    uint8_t b[32]; int8_t sb[32]; uint16_t w[16]; int16_t sw[16]; uint32_t u[8]; int32_t s[8]; uint64_t q[4]; int64_t sq[4]; float f[8]; double d[4];
};

struct X64Context {
    uint64_t r[16];              // rax rcx rdx rbx rsp rbp rsi rdi r8..r15
    V256 v[16];
    uint8_t cf, zf, sf, of, pf, af;
    uint32_t mxcsr;
    uint64_t gs_base;            // the thread's TEB
};

typedef void X64Function(X64Context&);
struct X64Entry { uint32_t rva; X64Function* function; };
#endif

namespace nue::legacy::xone {

enum Register : unsigned { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };

}  // namespace nue::legacy::xone
