// The kernel's parts, and how they find each other. A function of the kernel is a host function with the kernel's own name and signature:
//
//   NtStatus NtSetEvent(X86Context& ctx, uint32_t handle, Guest<int32_t> previous) {
//       Kernel& k = Kernel::of(ctx);
//       ...
//   }
//   void add_ke(Kernel& k) { NUE_XBOX_EXPORT(k.bridge.exports(), NtSetEvent); ... }
//
// - A pointer that comes from the title is turned into one of the host with k.ptr(previous): it may lie in the second view of RAM (0xF0000000), which Guest::in() does not
//   know. A buffer that chips or other threads fill later is kept by its guest address.
// - What a family remembers on the host is k.state<ItsStruct>(), so that this file does not change.
// - An error that the console raises instead of returning: k.raise(ctx, status).
// - The routine of an interrupt line is connected with k.state<hal::InterruptLines>().connect(...) (hal/interrupts.hpp), because a title may mask a line.
//
// Each folder has one family, one file per subject, and `add_<family>` in its exports.cpp. Nt functions stand with the family that does their work (NtSetEvent in ke,
// NtReadFile in io, NtClose in ob, NtAllocateVirtualMemory in mm).
#pragma once
#include "nue_legacy/xbox/system/system.hpp"

#include "ke/dispatcher.hpp"
#include "mm/virtual_memory.hpp"
#include "ob/objects.hpp"

#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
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

    // What a family keeps on the host, made at its first use and gone with the kernel, before objects and dispatcher: `struct Drives { ... };  k.state<Drives>().mounted`.
    template <class T> T& state() {
        std::shared_ptr<void>& s = states_[&state_key<T>];
        if (!s) s = std::make_shared<T>();
        return *static_cast<T*>(s.get());
    }

    Memory& memory() { return bridge.memory(); }
    Processor& processor() { return bridge.processor(); }
    template <class T> T* ptr(uint32_t address) { return bridge.memory().ptr<T>(address); }
    template <class T> T* ptr(Guest<T> pointer) { return pointer ? bridge.memory().ptr<T>(pointer.address) : nullptr; }
    std::string_view text(const AnsiString& s) { return s.Buffer ? std::string_view(ptr<char>(s.Buffer), s.Length) : std::string_view(); }
    std::string_view text(uint32_t ansi_string) { return ansi_string ? text(*ptr<AnsiString>(ansi_string)) : std::string_view(); }
    std::string text_at(uint32_t address, uint32_t most = 1024);    // up to the zero at its end; it also ends where no memory is
    static std::string hex(uint32_t value, int digits = 8);
    void log_once(const std::string& text) { if (said_.insert(text).second) bridge.log(text); }      // what would otherwise be said at every call

    // The kernel's pool (ExAllocatePool). Zeroed here; the console's is not.
    uint32_t allocate(uint32_t bytes) { return memory().allocate_system(bytes); }
    void free(uint32_t address) { memory().free_system(address); }
    // A variable the kernel exports: guest memory for it, provided under its ordinal.
    uint32_t add_variable(uint32_t ordinal, uint32_t bytes);
    void add_text(uint32_t ordinal, std::string_view text);         // an ANSI_STRING
    template <class T> T* variable(uint32_t ordinal) { return ptr<T>(bridge.exports().address(ordinal)); }

    // An exception in the caller of the kernel function that is running (KeReleaseMutant by a thread that does not own it): seh/ delivers it. Returns when a handler said
    // "continue"; without seh/ the title stops.
    void raise(X86Context& ctx, NtStatus status) { bridge.raise(ctx, *ptr<uint32_t>(ctx.esp.u32), uint32_t(status)); }

    // ---- time: 100 ns units
    uint64_t interrupt_time() { return bridge.clock().now() / 100; }            // since the console started
    uint64_t system_time() { return system_time_at_start + interrupt_time(); }  // since 1601, UTC
    uint64_t system_time_at_start = 0;

private:
    template <class T> static inline char state_key = 0;    // its address tells the types apart
    std::map<const void*, std::shared_ptr<void>> states_;
    std::set<std::string> said_;
};

void add_dbg(Kernel& k);        // dbg/     DbgPrint, breakpoints, KdDebugger...
void add_hal(Kernel& k);        // hal/     interrupts, SMBus, PCI, port buffers, the way out, the network's link
void add_ex(Kernel& k);         // ex/      settings memory, read-write locks, interlocked lists and 64-bit integers, the variables of time
void add_xe(Kernel& k);         // xe/      sections of the executable, what hardware and kernel this is, launch data
void add_av(Kernel& k);         // av/      display mode
void add_mm(Kernel& k);         // mm/      Mm..., Nt...VirtualMemory, ExAllocatePool...
void add_ob(Kernel& k);         // ob/      Ob..., NtClose, NtDuplicateObject, directories, symbolic links
void add_ke(Kernel& k);         // ke/      Ke..., Kf..., Interlocked..., Nt events, mutants, semaphores, timers, waits, completion ports
void add_ps(Kernel& k);         // ps/      threads
void add_io(Kernel& k);         // io/      Io..., Nt...File, Fsc...
void add_rtl(Kernel& k);        // rtl/     Rtl...
void add_seh(Kernel& k);        // seh/     RtlRaiseException, RtlUnwind, ExRaise..., KeBugCheck...
void add_xc(Kernel& k);         // xc/      SHA-1, RC4, HMAC, RSA, DES, AES

}  // namespace nue::legacy::xbox::system
