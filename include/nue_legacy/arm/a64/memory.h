// Guest memory for recompiled 64-bit code. Addresses are host addresses, kept as uint64_t: they wrap as the guest's do. Every access is made once, in order, at its
// width (relaxed atomics), so that the guest's own spin loops and lock-free code work; ordered accesses are sequentially consistent, which is what ldar and stlr mean
// to each other.
#pragma once
#include "nue_legacy/arm/a64/context.h"

namespace nue::legacy::arm {

template <class T> inline T a64_load(uint64_t a) { return __atomic_load_n(reinterpret_cast<const T*>(a), __ATOMIC_RELAXED); }
template <class T> inline void a64_store(uint64_t a, T v) { __atomic_store_n(reinterpret_cast<T*>(a), v, __ATOMIC_RELAXED); }
template <class T> inline T a64_load_ordered(uint64_t a) { return __atomic_load_n(reinterpret_cast<const T*>(a), __ATOMIC_SEQ_CST); }
template <class T> inline void a64_store_ordered(uint64_t a, T v) { __atomic_store_n(reinterpret_cast<T*>(a), v, __ATOMIC_SEQ_CST); }

// 16 bytes are one access to the console only in halves.
using a64_unaligned128 = unsigned __int128 __attribute__((aligned(1), may_alias));
inline unsigned __int128 a64_load128(uint64_t a) { return *reinterpret_cast<const volatile a64_unaligned128*>(a); }
inline void a64_store128(uint64_t a, unsigned __int128 v) { *reinterpret_cast<volatile a64_unaligned128*>(a) = v; }

// ---- exclusives: the reservation is the address, the width and the value that was read
template <class T> inline T a64_load_exclusive(A64Context& c, uint64_t a) {
    const T v = a64_load_ordered<T>(a);
    c.exclusive_address = a;
    c.exclusive_bytes = sizeof(T);
    c.exclusive_value[0] = uint64_t(v);
    if constexpr (sizeof(T) == 16) c.exclusive_value[1] = uint64_t(v >> 64);
    return v;
}
// 0: stored. 1: not, and memory was not touched.
template <class T> inline uint32_t a64_store_exclusive(A64Context& c, uint64_t a, T v) {
    if (c.exclusive_bytes != sizeof(T) || c.exclusive_address != a) return 1;
    c.exclusive_bytes = 0;
    T expected = T(c.exclusive_value[0]);
    if constexpr (sizeof(T) == 16) expected |= T(c.exclusive_value[1]) << 64;
    return !__atomic_compare_exchange_n(reinterpret_cast<T*>(a), &expected, v, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

}  // namespace nue::legacy::arm
