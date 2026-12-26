// The kernel's parts, and how they find each other. A function of the kernel is a host function with the kernel's own name and signature:
//
//   NtStatus NtSetEvent(X86Context& ctx, uint32_t handle, Guest<int32_t> previous) {
//       Kernel& k = Kernel::of(ctx);
//       ...
//   }
//   void add_ke(Kernel& k) { NUE_XBOX_EXPORT(k.bridge.exports(), NtSetEvent); ... }
//
// Each folder has one family, one file per subject, and `add_<family>` in its exports.cpp. Nt functions stand with the family that does their work (NtSetEvent in ke,
// NtReadFile in io, NtClose in ob, NtAllocateVirtualMemory in mm).
#pragma once
#include "nue_legacy/xbox/system/system.hpp"

#include "ke/dispatcher.hpp"
#include "mm/virtual_memory.hpp"
#include "ob/objects.hpp"

#include <span>
#include <string_view>

namespace nue::legacy::xbox::system {

using x86::Guest;
using x86::VarArgs;
using x86::X86Context;

class Kernel {
public:
    Kernel(Bridge& bridge, SystemConfig config);
    ~Kernel();
    static Kernel& of(X86Context& ctx) { return *Bridge::of(ctx).kernel; }

    Bridge& bridge;
    SystemConfig config;
    Objects objects;                                        // handles, names, references
    Dispatcher dispatcher;                                  // waits
    VirtualMemory virtual_memory;                           // the user region
    std::shared_ptr<void> io;                               // of io/: mounted devices

    Memory& memory() { return bridge.memory(); }
    Processor& processor() { return bridge.processor(); }
    template <class T> T* ptr(uint32_t address) { return bridge.memory().ptr<T>(address); }
    std::string_view text(const AnsiString& s) { return s.Buffer ? std::string_view(ptr<char>(s.Buffer), s.Length) : std::string_view(); }
    std::string_view text(uint32_t ansi_string) { return ansi_string ? text(*ptr<AnsiString>(ansi_string)) : std::string_view(); }

    // The kernel's pool (ExAllocatePool). Zeroed here; the console's is not.
    uint32_t allocate(uint32_t bytes) { return memory().allocate_system(bytes); }
    void free(uint32_t address) { memory().free_system(address); }
    // A variable the kernel exports: guest memory for it, provided under its ordinal.
    uint32_t add_variable(uint32_t ordinal, uint32_t bytes);
    template <class T> T* variable(uint32_t ordinal) { return ptr<T>(bridge.exports().address(ordinal)); }

    // ---- time: 100 ns units
    uint64_t interrupt_time() { return bridge.clock().now() / 100; }            // since the console started
    uint64_t system_time() { return system_time_at_start + interrupt_time(); }  // since 1601, UTC
    uint64_t system_time_at_start = 0;
};

void add_dbg(Kernel& k);        // dbg/     DbgPrint, breakpoints, KdDebugger...
void add_hal(Kernel& k);        // hal/     interrupts, SMBus, PCI, the way out
void add_ex(Kernel& k);         // ex/      settings memory, read-write locks, interlocked lists
void add_xe(Kernel& k);         // xe/      sections of the executable, what hardware and kernel this is, launch data
void add_av(Kernel& k);         // av/      display mode
void add_mm(Kernel& k);         // mm/      Mm..., Nt...VirtualMemory, ExAllocatePool...
void add_ob(Kernel& k);         // ob/      Ob..., NtClose, NtDuplicateObject, directories, symbolic links
void add_ke(Kernel& k);         // ke/      Ke..., Kf..., Interlocked..., Nt events, mutants, semaphores, timers, waits, completion ports
void add_ps(Kernel& k);         // ps/      threads
void add_io(Kernel& k);         // io/      Io..., Nt...File, Fsc...
void add_rtl(Kernel& k);        // rtl/     Rtl..., port buffers
void add_seh(Kernel& k);        // seh/     RtlRaiseException, RtlUnwind, ExRaise..., KeBugCheck...
void add_xc(Kernel& k);         // xc/      SHA-1, RC4, HMAC, RSA, DES, AES

}  // namespace nue::legacy::xbox::system
