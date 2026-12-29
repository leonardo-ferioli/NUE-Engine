// Guest memory for recompiled 64-bit code. Addresses are host addresses, kept as uint64_t: they wrap as the guest's do. Every access is made once, in order, at its
// width (relaxed atomics), so that the guest's own spin loops and lock-free code work; ordered accesses are sequentially consistent, which is what ldar and stlr mean
// to each other: a C++ release store and an acquire load behind it may pass each other on x86, and those of the console may not.
#pragma once
#include "nue_legacy/arm/a64/context.h"

namespace nue::legacy::arm {

template <class T> inline T a64_load(uint64_t a) { return __atomic_load_n(reinterpret_cast<const T*>(a), __ATOMIC_RELAXED); }
template <class T> inline void a64_store(uint64_t a, T v) { __atomic_store_n(reinterpret_cast<T*>(a), v, __ATOMIC_RELAXED); }
template <class T> inline T a64_load_ordered(uint64_t a) { return __atomic_load_n(reinterpret_cast<const T*>(a), __ATOMIC_SEQ_CST); }
template <class T> inline void a64_store_ordered(uint64_t a, T v) { __atomic_store_n(reinterpret_cast<T*>(a), v, __ATOMIC_SEQ_CST); }
template <class T> inline T a64_load_acquire(uint64_t a) { return __atomic_load_n(reinterpret_cast<const T*>(a), __ATOMIC_ACQUIRE); }      // ldapr: may pass an earlier stlr

// 16 bytes are one access to the console only in halves. A typedef: in `using x = type __attribute__((...))` clang drops the alignment without a word.
typedef unsigned __int128 a64_unaligned128 __attribute__((aligned(1), may_alias));
static_assert(alignof(a64_unaligned128) == 1);
inline unsigned __int128 a64_load128(uint64_t a) { return *reinterpret_cast<const volatile a64_unaligned128*>(a); }
inline void a64_store128(uint64_t a, unsigned __int128 v) { *reinterpret_cast<volatile a64_unaligned128*>(a) = v; }

// Two registers as one piece of memory, the first at the lower address.
inline uint64_t a64_pair(uint32_t low, uint32_t high) { return uint64_t(high) << 32 | low; }
inline unsigned __int128 a64_pair(uint64_t low, uint64_t high) { return static_cast<unsigned __int128>(high) << 64 | low; }

// ---- exclusives: the reservation is the address, the width and the value that was read. A store goes through when the value is still there; that it was another one in
// between, and is back, goes unnoticed (README.md of a64/emit). Order: __ATOMIC_SEQ_CST for ldaxr and stlxr, __ATOMIC_RELAXED for ldxr and stxr, behind which older
// compilers put a dmb.
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_load_exclusive(A64Context& c, uint64_t a) {
    const T v = __atomic_load_n(reinterpret_cast<const T*>(a), Order);
    c.exclusive_address = a;
    c.exclusive_bytes = sizeof(T);
    c.exclusive_value[0] = uint64_t(v);
    if constexpr (sizeof(T) == 16) c.exclusive_value[1] = uint64_t(v >> 64);
    return v;
}
// 0: stored. 1: not, and memory was not touched. The reservation is gone either way. At least an acquire, also for stxr: somebody may have taken a lock and given it back
// since the load, and then it is this exchange that sees the lock free. Without the order what follows could still read what the lock guards as it was before.
template <class T, int Order = __ATOMIC_SEQ_CST> inline uint32_t a64_store_exclusive(A64Context& c, uint64_t a, T v) {
    const bool held = c.exclusive_bytes == sizeof(T) && c.exclusive_address == a;
    c.exclusive_bytes = 0;
    if (!held) return 1;
    T expected = T(c.exclusive_value[0]);
    if constexpr (sizeof(T) == 16) expected |= T(c.exclusive_value[1]) << 64;
    constexpr int kOrder = Order == __ATOMIC_RELAXED ? __ATOMIC_ACQUIRE : Order;
    return !__atomic_compare_exchange_n(reinterpret_cast<T*>(a), &expected, v, false, kOrder, kOrder);
}

}  // namespace nue::legacy::arm
