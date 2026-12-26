// What an address in the guest means: the one table of a process that recompiled x86-64 code calls through. Both consoles of the family use it; a console's
// bridge adds its calling convention on top (PlayStation 4: nue_legacy/ps4/bridge/abi.hpp).
//
//   a host function gets an address        uint64_t a = x64::add_host(&function, "name");       goes in an import slot, a vtable, a callback
//   a loaded image gives its functions     x64::add_image("eboot.bin", base, size, functions, count);
//   the generated code calls an address    void x64_call(X64Context& c, uint64_t target) { nue::legacy::x64::call(c, target); }
//
// Host functions live in one reserved range, 16 bytes each, so telling them from the title's code is one comparison. An image's table is the recompiler's
// `<name>_functions`, sorted by RVA; the index built here has one entry for every 16 bytes of image, so a lookup is one read and a short scan.
// An address nobody registered stops the program with the names of the target and of the caller.
#pragma once
#include "nue_legacy/x64/x64_context.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace nue::legacy::x64 {

enum Register : unsigned { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };

// ---------------------------------------------------------------------------------------------------- stopping
// Something the layer cannot go on from: a call to nowhere, a trap, a missing import. The text goes to NUE's log and to stderr, then to the handler. The handler
// must not return: it ends the process, or leaves by throwing (tests do). If it returns, or there is none, the process is aborted.
using FatalHandler = void (*)(const char* text);
void set_fatal_handler(FatalHandler handler);
[[noreturn]] void fatal(const char* format, ...);

// ---------------------------------------------------------------------------------------------------- the table
// What a host function's address points to. The guest only calls it: it must not read the code there.
struct alignas(16) Slot { X64Function* function; const char* name; };

struct ImageMap {
    uint64_t base = 0, size = 0;          // size 0: the place is free
    const X64Entry* functions = nullptr;
    const uint32_t* first = nullptr;      // for every 16 bytes of the image, the first function at or after them
    uint32_t granules = 0, count = 0;
    char name[64] = {};
};
inline constexpr unsigned kMaxImages = 128;   // a PlayStation 4 title loads its program, its own libc and dozens of middleware modules

struct Tables {
    uint64_t slots_base = 0;              // host functions: [slots_base, slots_base + slots_bytes)
    uint64_t slots_bytes = 0;
    std::atomic<uint32_t> image_count{0};
    ImageMap images[kMaxImages];
    std::atomic<bool> trace{false};
};
extern Tables tables;

// Gives `function` an address the guest can call. `name` is for logs and must live as long as the process. Thread safe. Each call gives a new address.
uint64_t add_host(X64Function* function, const char* name);
// The first address of the range of host functions: nobody's. An offset from it is a way to say "which one" in 32 bits.
uint64_t hosts_base();

// The recompiled functions of an image already in memory, sorted by RVA. The array is kept, not copied. False: no room, an empty table or one out of order.
bool add_image(const char* name, uint64_t base, uint64_t size, const X64Entry* functions, uint32_t count);
void remove_image(uint64_t base);

X64Function* find(uint64_t address);                  // nullptr when nothing is registered there
const char* name_of(uint64_t address);                // the host function's name or the image's; "" when unknown
// "name+offset" for an address inside an image, the host function's name, or the number alone. Returns `out`.
const char* describe(uint64_t address, char* out, size_t size);

// Logs every call of a host function made through an address. `log` receives the slot and the context before the call; null: the six integer registers of the
// System V convention and the four of Windows.
using TraceCall = void (*)(X64Context& c, const Slot& slot);
void set_trace(bool on, TraceCall log = nullptr);
void trace_call(X64Context& c, const Slot& slot);

// A call to an address nobody registered. Never returns: says where and from where, and stops (fatal).
[[noreturn]] void unknown_target(X64Context& c, uint64_t target);

// The body of x64_call.
inline void call(X64Context& c, uint64_t target) {
    if (target - tables.slots_base < tables.slots_bytes) {
        const Slot& slot = *reinterpret_cast<const Slot*>(static_cast<uintptr_t>(target));
        if (tables.trace.load(std::memory_order_relaxed)) [[unlikely]] trace_call(c, slot);
        c.r[R11] = target;                // free in both calling conventions; a function shared by several addresses reads which one was called
        return slot.function(c);
    }
    const uint32_t count = tables.image_count.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < count; ++i) {
        const ImageMap& image = tables.images[i];
        const uint64_t rva = target - image.base;
        if (rva >= image.size) continue;
        if ((rva >> 4) >= image.granules) break;
        for (uint32_t k = image.first[rva >> 4]; k < image.count && image.functions[k].rva <= rva; ++k)
            if (image.functions[k].rva == rva) return image.functions[k].function(c);
        break;
    }
    unknown_target(c, target);
}

}  // namespace nue::legacy::x64
