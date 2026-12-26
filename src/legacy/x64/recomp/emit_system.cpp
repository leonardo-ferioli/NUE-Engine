// nue_x64_recomp, family "system": cpuid xgetbv rdtsc rdtscp syscall int int3 ud2 hlt pause nop endbr64 prefetch clflush lfence mfence sfence. Helpers: x64_system.h.
// Package x64-emit-system adds ldmxcsr stmxcsr fxsave fxrstor, AES, pclmulqdq, pcmpestri and its kin, SSE4A.
#include "families.h"

namespace nue::x64recomp {
namespace {

bool emit_nothing(Emit&) { return true; }              // hints, and orders the generated code already keeps

bool emit_plain(Emit& e) {
    switch (e.in.info.mnemonic) {
    case ZYDIS_MNEMONIC_CPUID: e.line("x64_cpuid(c);"); return true;
    case ZYDIS_MNEMONIC_XGETBV: e.line("x64_xgetbv(c);"); return true;
    case ZYDIS_MNEMONIC_RDTSC: e.line("x64_read_tsc(c);"); return true;
    case ZYDIS_MNEMONIC_RDTSCP: e.line("x64_read_tsc(c); c.r[1] = 0;"); return true;      // ecx: the processor's number
    case ZYDIS_MNEMONIC_SYSCALL: e.line("x64_syscall(c);"); return true;
    case ZYDIS_MNEMONIC_PAUSE: e.line("x64_pause(c);"); return true;
    case ZYDIS_MNEMONIC_MFENCE: e.line("x64_fence();"); return true;
    default: return false;
    }
}

bool emit_trap(Emit& e) { e.trap(text_of(e.in).c_str()); return true; }

}  // namespace

void register_system(Registry& r) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_NOP, ZYDIS_MNEMONIC_ENDBR64, ZYDIS_MNEMONIC_ENDBR32, ZYDIS_MNEMONIC_PREFETCH, ZYDIS_MNEMONIC_PREFETCHNTA, ZYDIS_MNEMONIC_PREFETCHT0,
                                  ZYDIS_MNEMONIC_PREFETCHT1, ZYDIS_MNEMONIC_PREFETCHT2, ZYDIS_MNEMONIC_PREFETCHW, ZYDIS_MNEMONIC_CLFLUSH, ZYDIS_MNEMONIC_LFENCE, ZYDIS_MNEMONIC_SFENCE})
        r.add(m, &emit_nothing);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CPUID, ZYDIS_MNEMONIC_XGETBV, ZYDIS_MNEMONIC_RDTSC, ZYDIS_MNEMONIC_RDTSCP, ZYDIS_MNEMONIC_SYSCALL, ZYDIS_MNEMONIC_PAUSE, ZYDIS_MNEMONIC_MFENCE})
        r.add(m, &emit_plain);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_INT3, ZYDIS_MNEMONIC_INT, ZYDIS_MNEMONIC_UD0, ZYDIS_MNEMONIC_UD1, ZYDIS_MNEMONIC_UD2, ZYDIS_MNEMONIC_HLT}) r.add(m, &emit_trap);
}

}  // namespace nue::x64recomp
