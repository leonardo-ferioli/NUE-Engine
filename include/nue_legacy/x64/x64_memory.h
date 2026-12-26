// Guest memory as the generated code reaches it. Included by x64_context.h.
//
// Address model. A guest address is a host address by default (the Xbox One layer and the PlayStation 4 bridge both give the title memory at the addresses it
// sees). A host that cannot do that defines X64_MEM_BASE (an expression, usually a global) before including x64_context.h: every access then goes to
// X64_MEM_BASE + address. The generated code never forms a pointer any other way, and addresses inside an image are always `<name>_image + rva`.
//
// Ordering. x86 keeps the stores of one thread in order for every other thread; ARM does not. With X64_ORDERED (1 by default on ARM64, 0 elsewhere) a load of
// guest memory is an acquire and a store is a release, which gives back what lock-free code of the title relies on. Accesses through the stack pointer
// (X64_STACK_LOAD, X64_STACK_STORE, push, pop) are the thread's own and stay plain. Atomic instructions (lock prefix, xchg) are in x64_atomic.h.
#ifndef NUE_LEGACY_X64_MEMORY_H
#define NUE_LEGACY_X64_MEMORY_H

#ifndef X64_MEM
#if defined(X64_MEM_BASE)
#define X64_MEM(address) (reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(X64_MEM_BASE)) + static_cast<uint64_t>(address))
#else
#define X64_MEM(address) (reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(static_cast<uint64_t>(address))))
#endif
#endif

#ifndef X64_ORDERED
#if defined(__aarch64__) || defined(_M_ARM64)
#define X64_ORDERED 1
#else
#define X64_ORDERED 0
#endif
#endif

// Plain access at any alignment: the thread's own stack, and everything when X64_ORDERED is 0.
template <class T> X64_INLINE T x64_load_plain(uint64_t address) {
    T value;
    std::memcpy(&value, X64_MEM(address), sizeof value);
    return value;
}
template <class T> X64_INLINE void x64_store_plain(uint64_t address, T value) { std::memcpy(X64_MEM(address), &value, sizeof value); }

#if X64_ORDERED && (defined(__GNUC__) || defined(__clang__))
// Integers of 1, 2, 4 or 8 bytes at their own alignment go through the processor's ordered access. Anything else (an unaligned address, a float, a vector) is a
// plain access with a full fence after it, which is correct and slower; the recompiler names functions that may skip it (config: plain_memory).
template <class T> X64_INLINE T x64_load(uint64_t address) {
    if constexpr (std::is_integral_v<T> && sizeof(T) <= 8) {
        if ((address & (sizeof(T) - 1)) == 0) return __atomic_load_n(reinterpret_cast<const T*>(X64_MEM(address)), __ATOMIC_ACQUIRE);
    }
    T value;
    std::memcpy(&value, X64_MEM(address), sizeof value);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    return value;
}
template <class T> X64_INLINE void x64_store(uint64_t address, T value) {
    if constexpr (std::is_integral_v<T> && sizeof(T) <= 8) {
        if ((address & (sizeof(T) - 1)) == 0) { __atomic_store_n(reinterpret_cast<T*>(X64_MEM(address)), value, __ATOMIC_RELEASE); return; }
    }
    std::memcpy(X64_MEM(address), &value, sizeof value);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}
#else
template <class T> X64_INLINE T x64_load(uint64_t address) { return x64_load_plain<T>(address); }
template <class T> X64_INLINE void x64_store(uint64_t address, T value) { x64_store_plain<T>(address, value); }
#endif

#ifndef X64_LOAD
#define X64_LOAD(T, address) x64_load<T>(address)
#define X64_STORE(T, address, value) x64_store<T>((address), static_cast<T>(value))
#define X64_STACK_LOAD(T, address) x64_load_plain<T>(address)
#define X64_STACK_STORE(T, address, value) x64_store_plain<T>((address), static_cast<T>(value))
#endif

// Vectors: `bytes` (4, 8, 16 or 32) at any alignment, the rest of the register zero. Plain accesses on every host: code that hands data to another thread does it
// with an integer afterwards, and a fence per vector is what makes ARM slow. X64_ORDERED_VECTORS puts it back for a title that needs it.
X64_INLINE void x64_vload(V256& v, uint64_t address, unsigned bytes) {
    v = V256{};
    std::memcpy(&v, X64_MEM(address), bytes);
#if X64_ORDERED && defined(X64_ORDERED_VECTORS)
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
#endif
}
X64_INLINE void x64_vstore(uint64_t address, const V256& v, unsigned bytes) {
#if X64_ORDERED && defined(X64_ORDERED_VECTORS)
    __atomic_thread_fence(__ATOMIC_RELEASE);
#endif
    std::memcpy(X64_MEM(address), &v, bytes);
}

// push and pop of 64-bit and 16-bit operands, as the instructions do them: the stack pointer moves first on a push, last on a pop.
X64_INLINE void x64_push64(X64Context& c, uint64_t value) { c.r[X64_RSP] -= 8; x64_store_plain<uint64_t>(c.r[X64_RSP], value); }
X64_INLINE uint64_t x64_pop64(X64Context& c) { const uint64_t value = x64_load_plain<uint64_t>(c.r[X64_RSP]); c.r[X64_RSP] += 8; return value; }
X64_INLINE void x64_push16(X64Context& c, uint16_t value) { c.r[X64_RSP] -= 2; x64_store_plain<uint16_t>(c.r[X64_RSP], value); }
X64_INLINE uint16_t x64_pop16(X64Context& c) { const uint16_t value = x64_load_plain<uint16_t>(c.r[X64_RSP]); c.r[X64_RSP] += 2; return value; }

#endif  // NUE_LEGACY_X64_MEMORY_H
