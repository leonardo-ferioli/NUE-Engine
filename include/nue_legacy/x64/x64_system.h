// cpuid, xgetbv, rdtsc, fences; and, from package x64-emit-system, mxcsr, fxsave, and the instructions too large to inline: AES, carry-less multiply, the string compares
// of SSE4.2, SSE4A. Written with src/legacy/x64/recomp/emit_system.cpp. Included by x64_context.h, after X64Context and x64_memory.h.
#ifndef NUE_LEGACY_X64_SYSTEM_H
#define NUE_LEGACY_X64_SYSTEM_H

X64_INLINE void x64_xgetbv(X64Context& c) { c.r[X64_RAX] = 7; c.r[X64_RDX] = 0; }     // x87, SSE and AVX state enabled, as leaf 0xD of the two consoles' cpuid says
X64_INLINE void x64_read_tsc(X64Context& c) {
    const uint64_t t = x64_rdtsc();
    c.r[X64_RAX] = uint32_t(t);
    c.r[X64_RDX] = t >> 32;
}
X64_INLINE void x64_fence() {
#if defined(__GNUC__) || defined(__clang__)
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

#endif  // NUE_LEGACY_X64_SYSTEM_H
