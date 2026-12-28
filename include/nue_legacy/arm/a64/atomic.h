// The atomic instructions of ARMv8.1 for recompiled 64-bit code: one access that reads, computes and writes, and answers what was there. T is an unsigned type of the
// width of the access; signed or not is in the name, as on the processor. Order: __ATOMIC_RELAXED for the plain forms; __ATOMIC_SEQ_CST for the ones with acquire,
// release or both, because an acquire of ARM also waits for the releases before it.
#pragma once
#include "nue_legacy/arm/a64/memory.h"

#include <type_traits>

namespace nue::legacy::arm {

template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_add(uint64_t a, T v) { return __atomic_fetch_add(reinterpret_cast<T*>(a), v, Order); }
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_clear(uint64_t a, T v) { return __atomic_fetch_and(reinterpret_cast<T*>(a), T(~v), Order); }   // ldclr: the bits of v
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_xor(uint64_t a, T v) { return __atomic_fetch_xor(reinterpret_cast<T*>(a), v, Order); }
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_set(uint64_t a, T v) { return __atomic_fetch_or(reinterpret_cast<T*>(a), v, Order); }
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_swap(uint64_t a, T v) { return __atomic_exchange_n(reinterpret_cast<T*>(a), v, Order); }

namespace a64_atomic {
template <class T, int Order, class Choice> inline T update(uint64_t a, Choice choice) {
    T* const p = reinterpret_cast<T*>(a);
    T old = __atomic_load_n(p, __ATOMIC_RELAXED);
    while (!__atomic_compare_exchange_n(p, &old, choice(old), true, Order, __ATOMIC_RELAXED)) {}
    return old;
}
}  // namespace a64_atomic
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_smax(uint64_t a, T v) {
    using S = std::make_signed_t<T>;
    return a64_atomic::update<T, Order>(a, [v](T old) { return S(old) > S(v) ? old : v; });
}
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_smin(uint64_t a, T v) {
    using S = std::make_signed_t<T>;
    return a64_atomic::update<T, Order>(a, [v](T old) { return S(old) < S(v) ? old : v; });
}
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_umax(uint64_t a, T v) { return a64_atomic::update<T, Order>(a, [v](T old) { return old > v ? old : v; }); }
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_fetch_umin(uint64_t a, T v) { return a64_atomic::update<T, Order>(a, [v](T old) { return old < v ? old : v; }); }

// cas and casp: `v` is stored where `expected` was. T: also unsigned __int128, on 16 aligned bytes.
template <class T, int Order = __ATOMIC_SEQ_CST> inline T a64_compare_swap(uint64_t a, T expected, T v) {
    (void)__atomic_compare_exchange_n(reinterpret_cast<T*>(a), &expected, v, false, Order, Order);
    return expected;
}

}  // namespace nue::legacy::arm
