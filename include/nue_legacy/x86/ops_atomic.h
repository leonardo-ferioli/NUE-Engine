// Helpers of generated code: the lock forms, xchg with memory, cmpxchg, cmpxchg8b, xadd.
//
// The guest's threads take turns, so among them every instruction is atomic already. The host threads behind the console's chips do not: what a title locks goes through
// the host's atomic operations, with the order of the processor (sequentially consistent). They need an aligned address in memory; an unaligned one, and hardware, are
// read and written.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"
#include "nue_legacy/x86/ops_bits.h"

namespace nue::legacy::x86 {

// Where the host can work on the operand in one piece, or null.
template <class T> X86_INLINE T* x86_shared(uint8_t* base, uint32_t address) {
    if (address & (sizeof(T) - 1)) return nullptr;
#ifdef X86_HIGH
    if (address >= X86_HIGH) {
#ifdef X86_ALIAS
        if (address - X86_ALIAS < X86_ALIAS_SIZE) return reinterpret_cast<T*>(base + uint32_t(address - X86_ALIAS + X86_ALIAS_TO));
#endif
        return nullptr;
    }
#endif
    return reinterpret_cast<T*>(base + address);
}

enum class X86Change { Exchange, Add, And, Or, Xor };
// Returns what was there before.
template <X86Change C, class T> X86_INLINE T x86_locked(X86Context& ctx, uint8_t* base, uint32_t address, T v) {
    if (T* p = x86_shared<T>(base, address)) {
        if constexpr (C == X86Change::Exchange) return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST);
        else if constexpr (C == X86Change::Add) return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST);
        else if constexpr (C == X86Change::And) return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST);
        else if constexpr (C == X86Change::Or) return __atomic_fetch_or(p, v, __ATOMIC_SEQ_CST);
        else return __atomic_fetch_xor(p, v, __ATOMIC_SEQ_CST);
    }
    const T old = x86_load<T>(ctx, base, address);
    x86_store<T>(ctx, base, address, C == X86Change::Exchange ? v : C == X86Change::Add ? T(old + v) : C == X86Change::And ? T(old & v) : C == X86Change::Or ? T(old | v) : T(old ^ v));
    return old;
}

template <class T> X86_INLINE T x86_lock_xchg(X86Context& ctx, uint8_t* base, uint32_t address, T v) { return x86_locked<X86Change::Exchange, T>(ctx, base, address, v); }

// The flags come from the value that was really there: the arithmetic is done again on it.
template <uint32_t N, class T> X86_INLINE void x86_lock_add(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_add<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, v), v); }
template <uint32_t N, class T> X86_INLINE void x86_lock_adc(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_adc<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, T(v + f.cf)), v); }
template <uint32_t N, class T> X86_INLINE void x86_lock_sub(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_sub<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, T(0 - v)), v); }
template <uint32_t N, class T> X86_INLINE void x86_lock_sbb(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_sbb<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, T(0 - v - f.cf)), v); }
template <uint32_t N, class T> X86_INLINE void x86_lock_inc(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a) { x86_inc<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, T(1))); }
template <uint32_t N, class T> X86_INLINE void x86_lock_dec(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a) { x86_dec<N, T>(f, x86_locked<X86Change::Add, T>(ctx, base, a, T(-1))); }
template <uint32_t N, class T> X86_INLINE void x86_lock_and(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_logic<N, T>(f, T(x86_locked<X86Change::And, T>(ctx, base, a, v) & v)); }
template <uint32_t N, class T> X86_INLINE void x86_lock_or(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_logic<N, T>(f, T(x86_locked<X86Change::Or, T>(ctx, base, a, v) | v)); }
template <uint32_t N, class T> X86_INLINE void x86_lock_xor(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) { x86_logic<N, T>(f, T(x86_locked<X86Change::Xor, T>(ctx, base, a, v) ^ v)); }
template <class T> X86_INLINE void x86_lock_not(X86Context& ctx, uint8_t* base, uint32_t a) { x86_locked<X86Change::Xor, T>(ctx, base, a, T(-1)); }
template <uint32_t N, class T> X86_INLINE void x86_lock_neg(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a) {
    T old;
    if (T* p = x86_shared<T>(base, a)) {
        old = __atomic_load_n(p, __ATOMIC_RELAXED);
        while (!__atomic_compare_exchange_n(p, &old, T(0 - old), true, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) {}
    } else {
        old = x86_load<T>(ctx, base, a);
        x86_store<T>(ctx, base, a, T(0 - old));
    }
    x86_neg<N, T>(f, old);
}
// `a` is the word that has the bit (x86_bit_address).
template <uint32_t N, class T> X86_INLINE void x86_lock_bts(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, uint32_t index) { x86_bt<N, T>(f, x86_locked<X86Change::Or, T>(ctx, base, a, x86_bit<T>(index)), index); }
template <uint32_t N, class T> X86_INLINE void x86_lock_btr(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, uint32_t index) { x86_bt<N, T>(f, x86_locked<X86Change::And, T>(ctx, base, a, T(~x86_bit<T>(index))), index); }
template <uint32_t N, class T> X86_INLINE void x86_lock_btc(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, uint32_t index) { x86_bt<N, T>(f, x86_locked<X86Change::Xor, T>(ctx, base, a, x86_bit<T>(index)), index); }

// Returns the old destination, which goes to the source register.
template <uint32_t N, class T> X86_INLINE T x86_lock_xadd(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) {
    const T old = x86_locked<X86Change::Add, T>(ctx, base, a, v);
    x86_add<N, T>(f, old, v);
    return old;
}

// `old` is the destination, the result its new value; the accumulator gets `old` when it was another.
template <uint32_t N, class T> X86_INLINE T x86_cmpxchg(X86Flags& f, X86Context& ctx, T old, T v) {
    const T expected = x86_accumulator<T>(ctx);
    x86_sub<N, T>(f, expected, old);
    if (expected == old) return v;
    x86_set_accumulator<T>(ctx, old);
    return old;
}
template <uint32_t N, class T> X86_INLINE void x86_lock_cmpxchg(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a, T v) {
    T* p = x86_shared<T>(base, a);
    if (!p) return x86_store<T>(ctx, base, a, x86_cmpxchg<N, T>(f, ctx, x86_load<T>(ctx, base, a), v));
    const T expected = x86_accumulator<T>(ctx);
    T old = expected;
    if (!__atomic_compare_exchange_n(p, &old, v, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) x86_set_accumulator<T>(ctx, old);
    x86_sub<N, T>(f, expected, old);
}
// edx:eax against 64 bits of memory; ecx:ebx goes there. Only ZF changes.
template <uint32_t N, bool Lock> X86_INLINE void x86_cmpxchg8b(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t a) {
    const uint64_t expected = uint64_t(ctx.edx.u32) << 32 | ctx.eax.u32, v = uint64_t(ctx.ecx.u32) << 32 | ctx.ebx.u32;
    uint64_t* p = Lock ? x86_shared<uint64_t>(base, a) : nullptr;
    uint64_t old = expected;
    if (p) __atomic_compare_exchange_n(p, &old, v, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    else {
        old = x86_load<uint64_t>(ctx, base, a);
        x86_store<uint64_t>(ctx, base, a, old == expected ? v : old);
    }
    if constexpr (N & X86_ZF) f.zf = old == expected;
    if (old == expected) return;
    ctx.eax.u32 = uint32_t(old);
    ctx.edx.u32 = uint32_t(old >> 32);
}

}  // namespace nue::legacy::x86
