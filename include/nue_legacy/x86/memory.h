// Guest memory from recompiled code. A guest address is 32 bits: an effective address is computed in uint32_t and wraps before the base is added.
//
//   x86_ram_load / x86_ram_store    memory for certain: the stack, addresses known when the code was translated, functions the configuration calls free of hardware
//   x86_load / x86_store            through a register: anything. From X86_HIGH on (x86_config.h) the address may be hardware, or a second view of memory
//   x86_hw_load / x86_hw_store      hardware for certain: an absolute address in that range
//
// Accesses are plain and may be unaligned, as on the processor. Generated code has a compiler barrier at each backward branch (code.h, X86_SAFEPOINT), so a loop that
// waits for memory reads it again. x86_config.h without X86_HIGH (a program that touches no hardware) makes x86_load the same as x86_ram_load.
#pragma once
#include "nue_legacy/x86/flags.h"
#include "nue_legacy/x86/machine.hpp"

#include <cstring>

namespace nue::legacy::x86 {

template <class T> X86_INLINE T x86_ram_load(const uint8_t* base, uint32_t address) { T v; std::memcpy(&v, base + address, sizeof(T)); return v; }
template <class T> X86_INLINE void x86_ram_store(uint8_t* base, uint32_t address, T value) { std::memcpy(base + address, &value, sizeof(T)); }

// Whole registers of the device, 32 bits at a time; 1 and 2 bytes as they are.
template <class T> [[gnu::noinline]] T x86_hw_load(X86Context& ctx, uint8_t* base, uint32_t address) {
#ifdef X86_ALIAS
    if (address - X86_ALIAS < X86_ALIAS_SIZE) return x86_ram_load<T>(base, address - X86_ALIAS + X86_ALIAS_TO);
#endif
    (void)base;
    T value;
    if constexpr (sizeof(T) <= 4) {
        const uint32_t v = ctx.machine->read(ctx, address, sizeof(T));
        std::memcpy(&value, &v, sizeof(T));
    } else {
        uint32_t v[sizeof(T) / 4];
        for (uint32_t n = 0; n < sizeof(T) / 4; ++n) v[n] = ctx.machine->read(ctx, address + 4 * n, 4);
        std::memcpy(&value, v, sizeof(T));
    }
    return value;
}
template <class T> [[gnu::noinline]] void x86_hw_store(X86Context& ctx, uint8_t* base, uint32_t address, T value) {
#ifdef X86_ALIAS
    if (address - X86_ALIAS < X86_ALIAS_SIZE) return x86_ram_store<T>(base, address - X86_ALIAS + X86_ALIAS_TO, value);
#endif
    (void)base;
    if constexpr (sizeof(T) <= 4) {
        uint32_t v = 0;
        std::memcpy(&v, &value, sizeof(T));
        ctx.machine->write(ctx, address, sizeof(T), v);
    } else {
        uint32_t v[sizeof(T) / 4];
        std::memcpy(v, &value, sizeof(T));
        for (uint32_t n = 0; n < sizeof(T) / 4; ++n) ctx.machine->write(ctx, address + 4 * n, 4, v[n]);
    }
}

template <class T> X86_INLINE T x86_load(X86Context& ctx, uint8_t* base, uint32_t address) {
#ifdef X86_HIGH
    if (address >= X86_HIGH) [[unlikely]] {
#ifdef X86_ALIAS
        if (address - X86_ALIAS < X86_ALIAS_SIZE) return x86_ram_load<T>(base, address - X86_ALIAS + X86_ALIAS_TO);
#endif
        return x86_hw_load<T>(ctx, base, address);
    }
#endif
    (void)ctx;
    return x86_ram_load<T>(base, address);
}
template <class T> X86_INLINE void x86_store(X86Context& ctx, uint8_t* base, uint32_t address, T value) {
#ifdef X86_HIGH
    if (address >= X86_HIGH) [[unlikely]] {
#ifdef X86_ALIAS
        if (address - X86_ALIAS < X86_ALIAS_SIZE) return x86_ram_store<T>(base, address - X86_ALIAS + X86_ALIAS_TO, value);
#endif
        return x86_hw_store<T>(ctx, base, address, value);
    }
#endif
    (void)ctx;
    x86_ram_store<T>(base, address, value);
}

X86_INLINE void x86_push32(X86Context& ctx, uint8_t* base, uint32_t value) { ctx.esp.u32 -= 4; x86_ram_store<uint32_t>(base, ctx.esp.u32, value); }
X86_INLINE uint32_t x86_pop32(X86Context& ctx, uint8_t* base) { const uint32_t v = x86_ram_load<uint32_t>(base, ctx.esp.u32); ctx.esp.u32 += 4; return v; }
X86_INLINE void x86_push16(X86Context& ctx, uint8_t* base, uint16_t value) { ctx.esp.u32 -= 2; x86_ram_store<uint16_t>(base, ctx.esp.u32, value); }
X86_INLINE uint16_t x86_pop16(X86Context& ctx, uint8_t* base) { const uint16_t v = x86_ram_load<uint16_t>(base, ctx.esp.u32); ctx.esp.u32 += 2; return v; }

}  // namespace nue::legacy::x86
