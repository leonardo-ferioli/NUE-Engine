// Guest memory as recompiled code reaches it: host address = base + guest address, big-endian. Included by code.h, after the generated ppc_config.h.
//
//   PPC_SLOW_ABOVE      (slow_above)      accesses at or above this address go to hooks->load / store: device registers, second views of the same memory
//   PPC_ORDERED_MEMORY  (ordered_memory)  every load acquires and every store releases, for games that hand data between threads without barriers. Costs
//                                         something on ARM64 only; x86-64 orders memory like that anyway
//   PPC_HARDWARE_FENCES (hardware_fences) sync, lwsync and eieio are fences for the processor too, and not only for the compiler
//
// A scalar access happens once, at its width and in program order (relaxed atomics): a loop that waits for another thread's store reads again each time.
#pragma once
#include "nue_legacy/ppc/context.h"

#include <atomic>

namespace nue::legacy::ppc {

template <size_t N> struct ppc_word_of;
template <> struct ppc_word_of<1> { using type = uint8_t; static constexpr type swap(type v) { return v; } };
template <> struct ppc_word_of<2> { using type = uint16_t; static constexpr type swap(type v) { return __builtin_bswap16(v); } };
template <> struct ppc_word_of<4> { using type = uint32_t; static constexpr type swap(type v) { return __builtin_bswap32(v); } };
template <> struct ppc_word_of<8> { using type = uint64_t; static constexpr type swap(type v) { return __builtin_bswap64(v); } };

// The options are template arguments, so that code of two configurations can live in one program. T is an unsigned integer; the results are native.
template <class T, uint32_t Slow, bool Ordered, class C> __attribute__((always_inline)) inline T ppc_load(C& ctx, uint8_t* base, uint32_t address) {
    if constexpr (Slow != 0)
        if (address >= Slow) [[unlikely]] return T(ctx.hooks->load(ctx, base, address, uint32_t(sizeof(T))));
    return ppc_word_of<sizeof(T)>::swap(__atomic_load_n(reinterpret_cast<T*>(base + address), Ordered ? __ATOMIC_ACQUIRE : __ATOMIC_RELAXED));
}
template <class T, uint32_t Slow, bool Ordered, class C> __attribute__((always_inline)) inline void ppc_store(C& ctx, uint8_t* base, uint32_t address, T value) {
    if constexpr (Slow != 0)
        if (address >= Slow) [[unlikely]] return ctx.hooks->store(ctx, base, address, value, uint32_t(sizeof(T)));
    __atomic_store_n(reinterpret_cast<T*>(base + address), ppc_word_of<sizeof(T)>::swap(value), Ordered ? __ATOMIC_RELEASE : __ATOMIC_RELAXED);
}
// The function's own frame: no other thread changes it, so the compiler may merge and drop these.
template <class T> inline T ppc_load_frame(const uint8_t* base, uint32_t address) { T v; std::memcpy(&v, base + address, sizeof v); return ppc_word_of<sizeof(T)>::swap(v); }
template <class T> inline void ppc_store_frame(uint8_t* base, uint32_t address, T value) { value = ppc_word_of<sizeof(T)>::swap(value); std::memcpy(base + address, &value, sizeof value); }

// Where the b or bc at `at` goes, by the word in memory: for branches that the game's own linker completed.
inline uint32_t ppc_linked_target(const uint8_t* base, uint32_t at) {
    const uint32_t w = ppc_load_frame<uint32_t>(base, at);
    const int32_t distance = w >> 26 == 18 ? (int32_t(w << 6) >> 6) & ~3 : int32_t(int16_t(w & 0xFFFCu));
    return (w & 2u ? 0u : at) + uint32_t(distance);
}

// Zeroes the block an address is in: dcbz and dcbz_l. 32 bytes on the 750 family, 128 on the Cell.
template <uint32_t Bytes, uint32_t Slow, class C> inline void ppc_zero_block(C& ctx, uint8_t* base, uint32_t address) {
    address &= ~(Bytes - 1);
    if constexpr (Slow != 0) if (address >= Slow) [[unlikely]] {
        for (uint32_t i = 0; i < Bytes; i += 8) ctx.hooks->store(ctx, base, address + i, 0, 8);
        return;
    }
    std::memset(base + address, 0, Bytes);
}

// ---- the write-gather pipe of GameCube and Wii, for the stores the recompiler knows to go there
template <class T> inline void ppc_pipe(PPCContext750& ctx, uint8_t* base, T value) {
    PPCPipe& p = *ctx.pipe;
    value = ppc_word_of<sizeof(T)>::swap(value);
    std::memcpy(p.bytes + p.count, &value, sizeof value);
    p.count += uint32_t(sizeof value);
    if (p.count >= 32) ctx.hooks->pipe_full(ctx, base);
}

// ---- reservations: lwarx, stwcx. and their 64-bit forms
template <class T, class C> inline T ppc_load_reserved(C& ctx, uint8_t* base, uint32_t address) {
    const T v = __atomic_load_n(reinterpret_cast<T*>(base + address), __ATOMIC_ACQUIRE);
    ctx.reserved.u64 = v;                                       // as it is in memory
    ctx.reserved_address = address;
    ctx.reserved_bytes = uint32_t(sizeof(T));
    return ppc_word_of<sizeof(T)>::swap(v);
}
template <class T, class C> inline void ppc_store_conditional(C& ctx, uint8_t* base, uint32_t address, T value) {
    const bool done = ctx.reserved_bytes == sizeof(T) && ctx.hooks->store_conditional(ctx, base, address, value, uint32_t(sizeof(T)));
    ctx.reserved_bytes = 0;
    ctx.cr0.lt = ctx.cr0.gt = 0;
    ctx.cr0.eq = done;
    ctx.cr0.so = ctx.xer.so;
}
// What the default hook does.
template <class T, class C> inline bool ppc_swap_reserved(C& ctx, uint8_t* base, uint32_t address, T value) {
    T expected = T(ctx.reserved.u64);
    return __atomic_compare_exchange_n(reinterpret_cast<T*>(base + address), &expected, ppc_word_of<sizeof(T)>::swap(value), false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
}

}  // namespace nue::legacy::ppc

#ifndef PPC_SLOW_ABOVE
#define PPC_SLOW_ABOVE 0u               // 0: there is no such address
#endif
#if defined(PPC_ORDERED_MEMORY) && !defined(__x86_64__) && !defined(_M_X64)
#define PPC_ORDERED true
#else
#define PPC_ORDERED false
#endif

#define PPC_LOAD_U8(a) ::nue::legacy::ppc::ppc_load<uint8_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_LOAD_U16(a) ::nue::legacy::ppc::ppc_load<uint16_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_LOAD_U32(a) ::nue::legacy::ppc::ppc_load<uint32_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_LOAD_U64(a) ::nue::legacy::ppc::ppc_load<uint64_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_STORE_U8(a, v) ::nue::legacy::ppc::ppc_store<uint8_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), uint8_t(v))
#define PPC_STORE_U16(a, v) ::nue::legacy::ppc::ppc_store<uint16_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), uint16_t(v))
#define PPC_STORE_U32(a, v) ::nue::legacy::ppc::ppc_store<uint32_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), uint32_t(v))
#define PPC_STORE_U64(a, v) ::nue::legacy::ppc::ppc_store<uint64_t, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), uint64_t(v))
#define PPC_STACK_LOAD_U8(a) ::nue::legacy::ppc::ppc_load_frame<uint8_t>(base, uint32_t(a))
#define PPC_STACK_LOAD_U16(a) ::nue::legacy::ppc::ppc_load_frame<uint16_t>(base, uint32_t(a))
#define PPC_STACK_LOAD_U32(a) ::nue::legacy::ppc::ppc_load_frame<uint32_t>(base, uint32_t(a))
#define PPC_STACK_LOAD_U64(a) ::nue::legacy::ppc::ppc_load_frame<uint64_t>(base, uint32_t(a))
#define PPC_STACK_STORE_U8(a, v) ::nue::legacy::ppc::ppc_store_frame<uint8_t>(base, uint32_t(a), uint8_t(v))
#define PPC_STACK_STORE_U16(a, v) ::nue::legacy::ppc::ppc_store_frame<uint16_t>(base, uint32_t(a), uint16_t(v))
#define PPC_STACK_STORE_U32(a, v) ::nue::legacy::ppc::ppc_store_frame<uint32_t>(base, uint32_t(a), uint32_t(v))
#define PPC_STACK_STORE_U64(a, v) ::nue::legacy::ppc::ppc_store_frame<uint64_t>(base, uint32_t(a), uint64_t(v))

#define PPC_ZERO_BLOCK(bytes, a) ::nue::legacy::ppc::ppc_zero_block<bytes, PPC_SLOW_ABOVE>(ctx, base, uint32_t(a))

// 16 bytes at a time, on the Cell. Volatile: the compiler must not reuse them across the relaxed scalar accesses.
#define PPC_GUEST_VLOAD(p) (*(volatile simde__m128i*)(p))
#define PPC_GUEST_VSTORE(p, v) (*(volatile simde__m128i*)(p) = (v))

#ifdef PPC_HARDWARE_FENCES
#define PPC_SYNC() std::atomic_thread_fence(std::memory_order_seq_cst)
#define PPC_LWSYNC() std::atomic_thread_fence(std::memory_order_acq_rel)
#define PPC_EIEIO() std::atomic_thread_fence(std::memory_order_acq_rel)
#else
#define PPC_SYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
#define PPC_LWSYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
#define PPC_EIEIO() std::atomic_signal_fence(std::memory_order_seq_cst)
#endif
#define PPC_ISYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
