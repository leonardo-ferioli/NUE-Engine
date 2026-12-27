// How a console's guest memory looks to recompiled code: a `Memory` structure per console, and the loads and stores built on it.
//
//   struct Memory {
//       static constexpr bool big_endian;                         byte order of the guest
//       static constexpr uint32_t code_mask;                      address bits that tell functions apart (FunctionTable)
//       static constexpr uint32_t fold(uint32_t address);         guest address -> offset from `base`: the same memory seen at several addresses becomes one
//       static constexpr bool is_device(uint32_t address);        true for addresses that are registers of a device, before folding
//       static constexpr bool has_devices;                        false: the test above is never made (PSP)
//   };
//
// Three forms, chosen by the recompiler for each instruction:
//   load / store                    the address may be anything: tested against the console's device ranges, then memory
//   load_memory / store_memory      the address is known to be memory (through the stack pointer or gp, or a constant): no test
//   Host::device_read / write       the address is a constant in a device range
//
// Memory accesses are relaxed atomics up to 8 bytes, for the reason ppc_context.h gives: each is done once, at its width and in program order, so that a loop that waits for a
// variable really reads it again.
#pragma once

#include "nue_legacy/mips/context.hpp"
#include "nue_legacy/mips/endian.hpp"
#include "nue_legacy/mips/host.hpp"

namespace nue::legacy::mips {

// No fold, no devices, little-endian: the family's own tests.
struct FlatMemory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = false;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t address) { return address; }
    static constexpr bool is_device(uint32_t) { return false; }
};
struct FlatBigEndianMemory : FlatMemory { static constexpr bool big_endian = true; };

template <class M, class T> inline T load_memory(const uint8_t* base, uint32_t address) {
    using R = detail::Raw<sizeof(T)>;
    using U = typename R::type;
    U raw = __atomic_load_n(reinterpret_cast<const U*>(base + M::fold(address)), __ATOMIC_RELAXED);
    if constexpr (M::big_endian) raw = R::swap(raw);
    T v;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}
template <class M, class T> inline void store_memory(uint8_t* base, uint32_t address, T v) {
    using R = detail::Raw<sizeof(T)>;
    using U = typename R::type;
    U raw;
    std::memcpy(&raw, &v, sizeof raw);
    if constexpr (M::big_endian) raw = R::swap(raw);
    __atomic_store_n(reinterpret_cast<U*>(base + M::fold(address)), raw, __ATOMIC_RELAXED);
}
template <class M> inline Reg128 load_memory128(const uint8_t* base, uint32_t address) {
    Reg128 v;
    std::memcpy(&v, base + M::fold(address & ~15u), 16);
    return v;
}
template <class M> inline void store_memory128(uint8_t* base, uint32_t address, const Reg128& v) { std::memcpy(base + M::fold(address & ~15u), &v, 16); }

template <class M, class T, class Context> inline T load(Context& ctx, const uint8_t* base, uint32_t address) {
    if constexpr (M::has_devices) {
        if (M::is_device(address)) [[unlikely]] {
            const uint64_t v = ctx.host->device_read(ctx, address, sizeof(T));
            T out;
            std::memcpy(&out, &v, sizeof out);
            return out;
        }
    }
    return load_memory<M, T>(base, address);
}
template <class M, class T, class Context> inline void store(Context& ctx, uint8_t* base, uint32_t address, T v) {
    if constexpr (M::has_devices) {
        if (M::is_device(address)) [[unlikely]] {
            uint64_t wide = 0;
            std::memcpy(&wide, &v, sizeof v);
            ctx.host->device_write(ctx, address, wide, sizeof(T));
            return;
        }
    }
    store_memory<M, T>(base, address, v);
}
template <class M, class Context> inline Reg128 load128(Context& ctx, const uint8_t* base, uint32_t address) {
    if constexpr (M::has_devices) if (M::is_device(address)) [[unlikely]] return ctx.host->device_read128(ctx, address & ~15u);
    return load_memory128<M>(base, address);
}
template <class M, class Context> inline void store128(Context& ctx, uint8_t* base, uint32_t address, const Reg128& v) {
    if constexpr (M::has_devices) if (M::is_device(address)) [[unlikely]] return ctx.host->device_write128(ctx, address & ~15u, v);
    store_memory128<M>(base, address, v);
}

// A guest pointer for host code. Null stays null.
template <class M, class T> inline T* guest_pointer(uint8_t* base, uint32_t address) { return address ? reinterpret_cast<T*>(base + M::fold(address)) : nullptr; }

}  // namespace nue::legacy::mips
