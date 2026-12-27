// Instructions with the lock prefix, xchg with memory, cmpxchg, xadd, cmpxchg8b and cmpxchg16b: atomic operations of the host. Written with
// src/legacy/x64/recomp/emit_atomic.cpp (package x64-emit-memory-ops). The table of what is there and the differences: src/legacy/x64/recomp/notes/memory_ops.md.
// Included by x64_context.h, after X64Context, x64_memory.h, x64_flags.h and x64_string.h.
//
// Every flag comes from the value that the operation really found in memory. T is the unsigned type of the operand's width, `live` as in x64_flags.h.
#ifndef NUE_LEGACY_X64_ATOMIC_H
#define NUE_LEGACY_X64_ATOMIC_H

// The atomic instructions of x86-64 take any address. Those of other processors stop the program on one that is not a multiple of the operand's size.
#ifndef X64_ATOMICS_NEED_ALIGNMENT
#if defined(__x86_64__) || defined(_M_X64)
#define X64_ATOMICS_NEED_ALIGNMENT 0
#else
#define X64_ATOMICS_NEED_ALIGNMENT 1
#endif
#endif

// A locked instruction is a full fence as well: nothing before it changes places with anything after it, whether it stored or not. On ARM64 a single atomic instruction
// (LSE) with acquire and release gives that when it stores; a loop of exclusive loads and stores does not. `complete`: it was the former, if the host has it.
X64_INLINE void x64_lock_fence(bool complete) {
#if X64_ORDERED
#if defined(__ARM_FEATURE_ATOMICS)
    if (complete) return;
#endif
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
    (void)complete;
}

// Compare and exchange of 16 bytes at an address that is a multiple of 16. False: `expected` receives what was there.
X64_INLINE bool x64_cas128(uint8_t* p, uint64_t* expected, const uint64_t* desired) {
#if defined(__x86_64__)
    // The instruction itself: the builtin is a call into a library where -mcx16 is not given. It wants a value in rbx, which the compiler may be using to reach its own stack
    // (a function with aligned variables and a catch, on Windows), so rbx is only borrowed; the other registers are named so that none of them can be rbx.
    bool done;
    uint64_t low = desired[0];
    __asm__ __volatile__("xchgq %%rbx, %%rsi\n\tlock cmpxchg16b (%%rdi)\n\txchgq %%rbx, %%rsi"
                         : "=@ccz"(done), "+a"(expected[0]), "+d"(expected[1]), "+S"(low) : "c"(desired[1]), "D"(p) : "memory");
    return done;
#else
    unsigned __int128* const whole = reinterpret_cast<unsigned __int128*>(p);
    unsigned __int128 seen = static_cast<unsigned __int128>(expected[1]) << 64 | expected[0];
    const unsigned __int128 wanted = static_cast<unsigned __int128>(desired[1]) << 64 | desired[0];
    const bool done = __atomic_compare_exchange_n(whole, &seen, wanted, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    expected[0] = uint64_t(seen);
    expected[1] = uint64_t(seen >> 64);
    return done;
#endif
}

// ---------------------------------------------------------------------------------------------------- addresses that are not aligned
// For operands that cross a boundary of 16 bytes: one lock per 64 bytes of memory, shared by blocks that are 2 KiB apart.
inline uint32_t x64_unaligned_locks[32] = {};

class X64UnalignedLock {
public:
    X64UnalignedLock(X64Context& c, uintptr_t address, size_t bytes) {
        const unsigned a = unsigned(address >> 6) % 32, b = unsigned((address + bytes - 1) >> 6) % 32;
        first_ = a < b ? a : b;                        // always in this order, or two threads could wait for each other
        second_ = a < b ? b : a;
        take(c, first_);
        if (second_ != first_) take(c, second_);
    }
    ~X64UnalignedLock() {
        if (second_ != first_) __atomic_store_n(&x64_unaligned_locks[second_], 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&x64_unaligned_locks[first_], 0u, __ATOMIC_RELEASE);
    }
    X64UnalignedLock(const X64UnalignedLock&) = delete;
    X64UnalignedLock& operator=(const X64UnalignedLock&) = delete;

private:
    static void take(X64Context& c, unsigned i) { while (__atomic_exchange_n(&x64_unaligned_locks[i], 1u, __ATOMIC_SEQ_CST) != 0) x64_pause(c); }
    unsigned first_, second_;
};

// Replaces the T at any address by next(T) and returns what was there. Inside an aligned word of 8 or 16 bytes the whole word is exchanged, which is atomic for everybody.
// Across a boundary of 16 the locks above make it atomic only for others that come this way. Not in line: it is rare. Used where X64_ATOMICS_NEED_ALIGNMENT is 1.
template <class T, class F> __attribute__((noinline)) T x64_unaligned_rmw(X64Context& c, uint8_t* p, F next) {
    const uintptr_t address = reinterpret_cast<uintptr_t>(p);
    const unsigned in8 = unsigned(address & 7), in16 = unsigned(address & 15);
    if (in8 + sizeof(T) <= 8) {
        uint64_t* const whole = reinterpret_cast<uint64_t*>(p - in8);
        const uint64_t mask = uint64_t(T(~T(0))) << (in8 * 8);
        uint64_t seen = __atomic_load_n(whole, __ATOMIC_RELAXED);
        for (;;) {
            const T old = T(seen >> (in8 * 8));
            const uint64_t wanted = (seen & ~mask) | uint64_t(T(next(old))) << (in8 * 8);
            if (__atomic_compare_exchange_n(whole, &seen, wanted, true, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return old;
        }
    }
    if (in16 + sizeof(T) <= 16) {
        uint64_t seen[2];                              // read in two halves: the exchange finds out if they do not belong together
        std::memcpy(seen, p - in16, sizeof seen);
        for (;;) {
            uint64_t wanted[2] = {seen[0], seen[1]};
            T old;
            std::memcpy(&old, reinterpret_cast<const uint8_t*>(seen) + in16, sizeof old);
            const T value = next(old);
            std::memcpy(reinterpret_cast<uint8_t*>(wanted) + in16, &value, sizeof value);
            if (x64_cas128(p - in16, seen, wanted)) return old;
        }
    }
    const X64UnalignedLock hold(c, address, sizeof(T));
    T old;
    std::memcpy(&old, p, sizeof old);
    const T value = next(old);
    if (value != old) std::memcpy(p, &value, sizeof value);
    return old;
}
X64_INLINE bool x64_unaligned(const uint8_t* p, size_t bytes) { return X64_ATOMICS_NEED_ALIGNMENT && (reinterpret_cast<uintptr_t>(p) & (bytes - 1)) != 0; }

// ---------------------------------------------------------------------------------------------------- lock op [m], v
// `atomic` is the host's operation, `combine` the same arithmetic on a value. Both give what was in memory before.
struct X64LockAdd {
    template <class T> X64_INLINE static T atomic(T* p, T v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
    template <class T> X64_INLINE static T combine(T old, T v) { return T(old + v); }
};
struct X64LockAnd {
    template <class T> X64_INLINE static T atomic(T* p, T v) { return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST); }
    template <class T> X64_INLINE static T combine(T old, T v) { return T(old & v); }
};
struct X64LockOr {
    template <class T> X64_INLINE static T atomic(T* p, T v) { return __atomic_fetch_or(p, v, __ATOMIC_SEQ_CST); }
    template <class T> X64_INLINE static T combine(T old, T v) { return T(old | v); }
};
struct X64LockXor {
    template <class T> X64_INLINE static T atomic(T* p, T v) { return __atomic_fetch_xor(p, v, __ATOMIC_SEQ_CST); }
    template <class T> X64_INLINE static T combine(T old, T v) { return T(old ^ v); }
};
struct X64LockExchange {
    template <class T> X64_INLINE static T atomic(T* p, T v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
    template <class T> X64_INLINE static T combine(T, T v) { return v; }
};
struct X64LockNegate {                                 // no processor has it as one instruction; the operand is not used
    template <class T> X64_INLINE static T atomic(T* p, T) {
        T old = __atomic_load_n(p, __ATOMIC_RELAXED);
        while (!__atomic_compare_exchange_n(p, &old, T(0 - old), true, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {}
        return old;
    }
    template <class T> X64_INLINE static T combine(T old, T) { return T(0 - old); }
};
template <class Op, class T> X64_INLINE T x64_locked(X64Context& c, uint64_t address, T v) {
    uint8_t* const p = X64_MEM(address);
    if (x64_unaligned(p, sizeof(T))) {
        const T old = x64_unaligned_rmw<T>(c, p, [v](T seen) { return Op::combine(seen, v); });
        x64_lock_fence(false);
        return old;
    }
    const T old = Op::atomic(reinterpret_cast<T*>(p), v);
    x64_lock_fence(true);
    return old;
}

template <class T> X64_INLINE void x64_lock_add(X64Context& c, uint64_t address, T v, uint32_t live) { x64_add<T>(c, x64_locked<X64LockAdd, T>(c, address, v), v, live); }
template <class T> X64_INLINE void x64_lock_adc(X64Context& c, uint64_t address, T v, uint32_t live) { x64_adc<T>(c, x64_locked<X64LockAdd, T>(c, address, T(v + c.cf)), v, live); }
template <class T> X64_INLINE void x64_lock_sub(X64Context& c, uint64_t address, T v, uint32_t live) { x64_sub<T>(c, x64_locked<X64LockAdd, T>(c, address, T(0 - v)), v, live); }
template <class T> X64_INLINE void x64_lock_sbb(X64Context& c, uint64_t address, T v, uint32_t live) { x64_sbb<T>(c, x64_locked<X64LockAdd, T>(c, address, T(0 - v - c.cf)), v, live); }
template <class T> X64_INLINE void x64_lock_and(X64Context& c, uint64_t address, T v, uint32_t live) { x64_and<T>(c, x64_locked<X64LockAnd, T>(c, address, v), v, live); }
template <class T> X64_INLINE void x64_lock_or(X64Context& c, uint64_t address, T v, uint32_t live) { x64_or<T>(c, x64_locked<X64LockOr, T>(c, address, v), v, live); }
template <class T> X64_INLINE void x64_lock_xor(X64Context& c, uint64_t address, T v, uint32_t live) { x64_xor<T>(c, x64_locked<X64LockXor, T>(c, address, v), v, live); }
template <class T> X64_INLINE void x64_lock_inc(X64Context& c, uint64_t address, uint32_t live) { x64_inc<T>(c, x64_locked<X64LockAdd, T>(c, address, T(1)), live); }
template <class T> X64_INLINE void x64_lock_dec(X64Context& c, uint64_t address, uint32_t live) { x64_dec<T>(c, x64_locked<X64LockAdd, T>(c, address, T(~T(0))), live); }
template <class T> X64_INLINE void x64_lock_neg(X64Context& c, uint64_t address, uint32_t live) { x64_neg<T>(c, x64_locked<X64LockNegate, T>(c, address, T(0)), live); }
template <class T> X64_INLINE void x64_lock_not(X64Context& c, uint64_t address, uint32_t) { x64_locked<X64LockXor, T>(c, address, T(~T(0))); }       // no flag

// The result of these two goes to the register operand.
template <class T> X64_INLINE T x64_lock_xchg(X64Context& c, uint64_t address, T v) { return x64_locked<X64LockExchange, T>(c, address, v); }
template <class T> X64_INLINE T x64_lock_xadd(X64Context& c, uint64_t address, T v, uint32_t live) {
    const T old = x64_locked<X64LockAdd, T>(c, address, v);
    x64_add<T>(c, old, v, live);
    return old;
}

// ---------------------------------------------------------------------------------------------------- lock bts, btr, btc
// A bit offset in a register is signed and may be far outside the operand: the operand is then the one that holds the bit. An immediate only counts inside it.
template <class T> X64_INLINE uint64_t x64_lock_bit_address(uint64_t address, T offset) {
    constexpr unsigned kShift = sizeof(T) == 2 ? 4 : sizeof(T) == 4 ? 5 : 6;
    return address + uint64_t(int64_t(typename X64Wide<T>::Signed(offset)) >> kShift) * sizeof(T);
}
template <class T> X64_INLINE T x64_lock_bit(T offset) { return T(T(1) << (offset & (sizeof(T) * 8 - 1))); }
template <class T> X64_INLINE void x64_lock_bts(X64Context& c, uint64_t address, T offset, uint32_t live) {                   // CF is the bit as it was; no other flag
    const T bit = x64_lock_bit<T>(offset), old = x64_locked<X64LockOr, T>(c, address, bit);
    if (live & X64_F_CF) c.cf = (old & bit) != 0;
}
template <class T> X64_INLINE void x64_lock_btr(X64Context& c, uint64_t address, T offset, uint32_t live) {
    const T bit = x64_lock_bit<T>(offset), old = x64_locked<X64LockAnd, T>(c, address, T(~bit));
    if (live & X64_F_CF) c.cf = (old & bit) != 0;
}
template <class T> X64_INLINE void x64_lock_btc(X64Context& c, uint64_t address, T offset, uint32_t live) {
    const T bit = x64_lock_bit<T>(offset), old = x64_locked<X64LockXor, T>(c, address, bit);
    if (live & X64_F_CF) c.cf = (old & bit) != 0;
}

// ---------------------------------------------------------------------------------------------------- compare and exchange
template <class T> X64_INLINE bool x64_lock_cas(X64Context& c, uint64_t address, T& expected, T desired) {
    uint8_t* const p = X64_MEM(address);
    if (x64_unaligned(p, sizeof(T))) {
        const T wanted = expected;
        expected = x64_unaligned_rmw<T>(c, p, [wanted, desired](T seen) { return seen == wanted ? desired : seen; });
        x64_lock_fence(false);
        return expected == wanted;
    }
    const bool done = __atomic_compare_exchange_n(reinterpret_cast<T*>(p), &expected, desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    x64_lock_fence(done);
    return done;
}
// The flags of accumulator - destination. When they differ the accumulator receives the destination, and with 32 bits loses its upper half; when they are equal it is
// not written at all.
template <class T> X64_INLINE void x64_lock_cmpxchg(X64Context& c, uint64_t address, T desired, uint32_t live) {
    const T accumulator = T(c.r[X64_RAX]);
    T seen = accumulator;
    const bool done = x64_lock_cas<T>(c, address, seen, desired);
    x64_sub<T>(c, accumulator, seen, live);
    if (!done) x64_set_accumulator<T>(c, seen);
}
template <class T> X64_INLINE bool x64_cmpxchg_equal(X64Context& c, T destination, uint32_t live) {                             // the first half of the plain form
    const T accumulator = T(c.r[X64_RAX]);
    x64_sub<T>(c, accumulator, destination, live);
    return accumulator == destination;
}

// edx:eax against 8 bytes of memory, ecx:ebx to put there. ZF is the only flag.
X64_INLINE void x64_cmpxchg8b_result(X64Context& c, bool done, uint64_t seen, uint32_t live) {
    if (live & X64_F_ZF) c.zf = done;
    if (done) return;
    c.r[X64_RAX] = uint32_t(seen);
    c.r[X64_RDX] = seen >> 32;
}
X64_INLINE void x64_lock_cmpxchg8b(X64Context& c, uint64_t address, uint32_t live) {
    uint64_t seen = c.r[X64_RDX] << 32 | uint32_t(c.r[X64_RAX]);
    const bool done = x64_lock_cas<uint64_t>(c, address, seen, c.r[X64_RCX] << 32 | uint32_t(c.r[X64_RBX]));
    x64_cmpxchg8b_result(c, done, seen, live);
}
X64_INLINE void x64_cmpxchg8b(X64Context& c, uint64_t address, uint32_t live) {
    const uint64_t seen = X64_LOAD(uint64_t, address);
    const bool done = seen == (c.r[X64_RDX] << 32 | uint32_t(c.r[X64_RAX]));
    if (done) X64_STORE(uint64_t, address, c.r[X64_RCX] << 32 | uint32_t(c.r[X64_RBX]));
    x64_cmpxchg8b_result(c, done, seen, live);
}
// rdx:rax against 16 bytes, rcx:rbx to put there. An address that is not a multiple of 16 is a fault on the processor. `at`: the instruction's address, for the message.
X64_INLINE void x64_cmpxchg16b_result(X64Context& c, bool done, const uint64_t* seen, uint32_t live) {
    if (live & X64_F_ZF) c.zf = done;
    if (done) return;
    c.r[X64_RAX] = seen[0];
    c.r[X64_RDX] = seen[1];
}
X64_INLINE void x64_lock_cmpxchg16b(X64Context& c, uint64_t address, uint64_t at, uint32_t live) {
    if (address & 15) x64_trap(c, at, "cmpxchg16b on an address that is not a multiple of 16");
    uint64_t seen[2] = {c.r[X64_RAX], c.r[X64_RDX]};
    const uint64_t desired[2] = {c.r[X64_RBX], c.r[X64_RCX]};
    const bool done = x64_cas128(X64_MEM(address), seen, desired);
    x64_lock_fence(done);
    x64_cmpxchg16b_result(c, done, seen, live);
}
X64_INLINE void x64_cmpxchg16b(X64Context& c, uint64_t address, uint64_t at, uint32_t live) {
    if (address & 15) x64_trap(c, at, "cmpxchg16b on an address that is not a multiple of 16");
    const uint64_t seen[2] = {X64_LOAD(uint64_t, address), X64_LOAD(uint64_t, address + 8)};
    const bool done = seen[0] == c.r[X64_RAX] && seen[1] == c.r[X64_RDX];
    if (done) {
        X64_STORE(uint64_t, address, c.r[X64_RBX]);
        X64_STORE(uint64_t, address + 8, c.r[X64_RCX]);
    }
    x64_cmpxchg16b_result(c, done, seen, live);
}

#endif  // NUE_LEGACY_X64_ATOMIC_H
