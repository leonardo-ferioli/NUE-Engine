// How a console's guest memory looks to recompiled code: a `Memory` structure per console, and the loads and stores built on it.
//
//   struct Memory {
//       static constexpr bool big_endian;                         byte order of the guest
//       static constexpr bool direct(uint32_t address);           the address is plain memory, in a view that the generated code reads and writes without asking anybody
//       static constexpr uint32_t offset(uint32_t address);       where it is from `base`, for an address that is direct
//       static constexpr uint32_t code_mask;                      address bits that tell functions apart: the views of the address space are the same code (FunctionTable)
//       static uint8_t* inner(Context&, uint32_t address);        small memories inside the processor (store queues, the cache as memory), or null
//   };
//
// Both consoles show the same memory at several addresses and hang devices between them. One compare finds the view that programs live in; everything else goes to Host::read and write, which fold the other
// views and find the device. Main memory lies in the arena at the address programs use, so `(uint32_t)host pointer` is an address the program would know.
//
// Three forms, chosen by the recompiler for each instruction:
//   load / store                    the address may be anything
//   load_memory / store_memory      the address is known to be direct: a constant, a literal
//   load_inner / store_inner        in functions that are seen to use a store queue or the cache as memory: that is looked at first
//
// Accesses are relaxed atomics, each done once, at its width and in program order, so that a loop that waits for a variable really reads it again.
#pragma once

#include "nue_legacy/machine/endian.hpp"
#include "nue_legacy/sh/host.hpp"

namespace nue::legacy::sh {

using machine::load_guest;
using machine::store_guest;

// No devices, no views: the family's own tests.
struct FlatMemory {
    static constexpr bool big_endian = false;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr bool direct(uint32_t) { return true; }
    static constexpr uint32_t offset(uint32_t address) { return address; }
    static uint8_t* inner(Context&, uint32_t) { return nullptr; }
};
struct FlatBigEndianMemory : FlatMemory { static constexpr bool big_endian = true; };

namespace detail {
template <class M, class T> inline T load_at(const uint8_t* p) {
    using R = machine::detail::Raw<sizeof(T)>;
    using U = typename R::type;
    U raw = __atomic_load_n(reinterpret_cast<const U*>(p), __ATOMIC_RELAXED);
    if constexpr (M::big_endian) raw = R::swap(raw);
    T v;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}
template <class M, class T> inline void store_at(uint8_t* p, T v) {
    using R = machine::detail::Raw<sizeof(T)>;
    using U = typename R::type;
    U raw;
    std::memcpy(&raw, &v, sizeof raw);
    if constexpr (M::big_endian) raw = R::swap(raw);
    __atomic_store_n(reinterpret_cast<U*>(p), raw, __ATOMIC_RELAXED);
}
}  // namespace detail

template <class M, class T> inline T load_memory(const uint8_t* base, uint32_t address) { return detail::load_at<M, T>(base + M::offset(address)); }
template <class M, class T> inline void store_memory(uint8_t* base, uint32_t address, T v) { detail::store_at<M, T>(base + M::offset(address), v); }

template <class M, class T> inline T load(Context& ctx, const uint8_t* base, uint32_t address) {
    if (M::direct(address)) [[likely]] return load_memory<M, T>(base, address);
    return T(ctx.host->read(ctx, address, sizeof(T)));
}
template <class M, class T> inline void store(Context& ctx, uint8_t* base, uint32_t address, T v) {
    if (M::direct(address)) [[likely]] return store_memory<M, T>(base, address, v);
    ctx.host->write(ctx, address, uint64_t(v), sizeof(T));
}
template <class M, class T> inline T load_inner(Context& ctx, const uint8_t* base, uint32_t address) {
    if (const uint8_t* p = M::inner(ctx, address)) return detail::load_at<M, T>(p);
    return load<M, T>(ctx, base, address);
}
template <class M, class T> inline void store_inner(Context& ctx, uint8_t* base, uint32_t address, T v) {
    if (uint8_t* p = M::inner(ctx, address)) return detail::store_at<M, T>(p, v);
    store<M, T>(ctx, base, address, v);
}

// `tas.b`: T = the byte was 0; bit 7 is set. Both processors of the Saturn run on one host thread, one at a time, so nothing can come between.
template <class M> inline uint32_t test_and_set(Context& ctx, uint8_t* base, uint32_t address) {
    const uint8_t v = load<M, uint8_t>(ctx, base, address);
    store<M, uint8_t>(ctx, base, address, uint8_t(v | 0x80));
    return v == 0;
}

// A guest pointer for host code: null when it is 0 or not plain memory in the usual view.
template <class M, class T> inline T* guest_pointer(uint8_t* base, uint32_t address) { return address && M::direct(address) ? reinterpret_cast<T*>(base + M::offset(address)) : nullptr; }

}  // namespace nue::legacy::sh
