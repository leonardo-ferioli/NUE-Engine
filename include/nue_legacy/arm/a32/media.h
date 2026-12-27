// What the ARMv6 added, for recompiled code of the Nintendo 3DS: arithmetic on parts of a register, dual multiplications, saturation to any width, exclusive loads and
// stores, and the processor's state. Written from ARM's description of the instructions. src/legacy/arm/a32/emit/MEDIA.md has the table.
//
// The arithmetic is pure: `q` (the sticky flag) and `ge` (four bits, one for each byte of the last plain parallel addition or subtraction) come as references, and only the
// instructions that have them on the console take them. Operands are in the order of the assembler: n and m, then what is added.
#pragma once
#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"

namespace nue::legacy::arm {

// ---- lanes: a word as four bytes or two halfwords that do not touch each other, all at once in one register of the host. `High` is the upper bit of each lane
inline constexpr uint32_t kA32Bytes = 0x80808080, kA32Halves = 0x80008000;

template <uint32_t High> struct A32Lanes {
    static constexpr uint32_t kTop = High == kA32Bytes ? 7 : 15, kLow = High >> kTop;                           // the number of the upper bit; the lowest bit of each lane
    static constexpr uint32_t add(uint32_t a, uint32_t b) { return ((a & ~High) + (b & ~High)) ^ ((a ^ b) & High); }
    static constexpr uint32_t sub(uint32_t a, uint32_t b) { return ((a | High) - (b & ~High)) ^ (~(a ^ b) & High); }
    // What a lane carries out or borrows, at its upper bit.
    static constexpr uint32_t carries(uint32_t a, uint32_t b) { return ((a & b) | ((a | b) & ~add(a, b))) & High; }
    static constexpr uint32_t borrows(uint32_t a, uint32_t b) { return ((~a & b) | ((~a | b) & sub(a, b))) & High; }
    // Half of the sum and of the difference, rounded down, with the bit that the lane has no room for. The difference is the rounded-up mean of a and 255 - b, less 128.
    static constexpr uint32_t half_add(uint32_t a, uint32_t b) { return (a & b) + (((a ^ b) & ~kLow) >> 1); }
    static constexpr uint32_t half_sub(uint32_t a, uint32_t b) { return ((a | ~b) - ((~(a ^ b) & ~kLow) >> 1)) ^ High; }
    // All bits of the lanes whose upper bit is set.
    static constexpr uint32_t whole(uint32_t flags) { return (flags - (flags >> kTop)) | flags; }
    static constexpr uint32_t choose(uint32_t mask, uint32_t a, uint32_t b) { return (a & mask) | (b & ~mask); }
    // The end of the signed range on the side of a: 0x7F or 0x80.
    static constexpr uint32_t limit(uint32_t a) { return ~High + ((a & High) >> kTop); }
    static constexpr uint32_t ge(uint32_t flags) {
        if constexpr (High == kA32Bytes) return ((flags >> 7) * 0x01020408u) >> 24 & 15;
        else return (flags >> 15 & 1) * 3 | (flags >> 31) * 12;
    }
};
constexpr uint32_t a32_halves(uint32_t low, uint32_t high) { return (low & 0xFFFF) | high << 16; }

// ---- the parallel additions and subtractions: six kinds of six
enum class A32Kind : uint8_t { S, Q, Sh, U, Uq, Uh };                                                          // wrapping, saturating, halving; signed and unsigned
enum class A32Lane : uint8_t { Add16, Asx, Sax, Sub16, Add8, Sub8 };
struct A32Parallel { uint32_t value, flags; };                                                                 // flags: at the upper bit of each lane, for S and U

template <A32Kind kind, uint32_t High> constexpr A32Parallel a32_each(uint32_t a, uint32_t b, bool subtract) {
    using L = A32Lanes<High>;
    const uint32_t wrapped = subtract ? L::sub(a, b) : L::add(a, b);
    switch (kind) {
        case A32Kind::S: {                                      // the exact sum, one bit wider than the lane, is not negative
            const uint32_t half = subtract ? L::half_sub(a ^ High, b ^ High) : L::half_add(a ^ High, b ^ High) ^ High;
            return {wrapped, ~half & High};
        }
        case A32Kind::Q: {
            const uint32_t over = (subtract ? a ^ b : ~(a ^ b)) & (a ^ wrapped) & High;
            return {L::choose(L::whole(over), L::limit(a), wrapped), 0};
        }
        case A32Kind::Sh: return {subtract ? L::half_sub(a ^ High, b ^ High) : L::half_add(a ^ High, b ^ High) ^ High, 0};
        case A32Kind::U: return {wrapped, subtract ? ~L::borrows(a, b) & High : L::carries(a, b)};
        case A32Kind::Uq: return {subtract ? wrapped & ~L::whole(L::borrows(a, b)) : wrapped | L::whole(L::carries(a, b)), 0};
        case A32Kind::Uh: return {subtract ? L::half_sub(a, b) : L::half_add(a, b), 0};
    }
    return {wrapped, 0};
}
// The answer has the four bits of GE in `flags`.
template <A32Kind kind, A32Lane lane> constexpr A32Parallel a32_parallel(uint32_t n, uint32_t m) {
    if constexpr (lane == A32Lane::Add8 || lane == A32Lane::Sub8) {
        const A32Parallel r = a32_each<kind, kA32Bytes>(n, m, lane == A32Lane::Sub8);
        return {r.value, A32Lanes<kA32Bytes>::ge(r.flags)};
    } else if constexpr (lane == A32Lane::Add16 || lane == A32Lane::Sub16) {
        const A32Parallel r = a32_each<kind, kA32Halves>(n, m, lane == A32Lane::Sub16);
        return {r.value, A32Lanes<kA32Halves>::ge(r.flags)};
    } else {                                                    // the halves of m change places. asx: the upper lane adds, the lower one subtracts
        const uint32_t crossed = a32_ror(m, 16);
        const A32Parallel low = a32_each<kind, kA32Halves>(n, crossed, lane == A32Lane::Asx), high = a32_each<kind, kA32Halves>(n, crossed, lane == A32Lane::Sax);
        return {(low.value & 0xFFFF) | (high.value & 0xFFFF0000), A32Lanes<kA32Halves>::ge((low.flags & 0x8000) | (high.flags & 0x80000000))};
    }
}
#define A32_PARALLEL_GE(name, kind, lane) \
    constexpr uint32_t a32_##name(uint32_t n, uint32_t m, uint32_t& ge) { const A32Parallel r = a32_parallel<A32Kind::kind, A32Lane::lane>(n, m); ge = r.flags; return r.value; }
#define A32_PARALLEL(name, kind, lane) constexpr uint32_t a32_##name(uint32_t n, uint32_t m) { return a32_parallel<A32Kind::kind, A32Lane::lane>(n, m).value; }
#define A32_PARALLEL_SIX(each, prefix, kind) \
    each(prefix##add16, kind, Add16) each(prefix##asx, kind, Asx) each(prefix##sax, kind, Sax) each(prefix##sub16, kind, Sub16) each(prefix##add8, kind, Add8) each(prefix##sub8, kind, Sub8)
A32_PARALLEL_SIX(A32_PARALLEL_GE, s, S)                         // a32_sadd16(n, m, ge), a32_sasx, a32_ssax, a32_ssub16, a32_sadd8, a32_ssub8
A32_PARALLEL_SIX(A32_PARALLEL_GE, u, U)
A32_PARALLEL_SIX(A32_PARALLEL, q, Q)                            // a32_qadd16(n, m) and so on: neither GE nor the sticky flag
A32_PARALLEL_SIX(A32_PARALLEL, sh, Sh)
A32_PARALLEL_SIX(A32_PARALLEL, uq, Uq)
A32_PARALLEL_SIX(A32_PARALLEL, uh, Uh)
#undef A32_PARALLEL_SIX
#undef A32_PARALLEL
#undef A32_PARALLEL_GE

constexpr uint32_t a32_sel(uint32_t n, uint32_t m, uint32_t ge) {                                              // each byte of n where its bit is set, of m elsewhere
    const uint32_t mask = ((ge * 0x00204081u) & 0x01010101u) * 0xFF;
    return (n & mask) | (m & ~mask);
}

// ---- extension. The tool turns m before, and adds after: a word, or halfword by halfword
constexpr uint32_t a32_sxtb(uint32_t v) { return uint32_t(int32_t(int8_t(uint8_t(v)))); }
constexpr uint32_t a32_sxth(uint32_t v) { return uint32_t(int32_t(int16_t(uint16_t(v)))); }
constexpr uint32_t a32_uxtb(uint32_t v) { return v & 0xFF; }
constexpr uint32_t a32_uxth(uint32_t v) { return v & 0xFFFF; }
constexpr uint32_t a32_sxtb16(uint32_t v) { return a32_halves(a32_sxtb(v), a32_sxtb(v >> 16)); }
constexpr uint32_t a32_uxtb16(uint32_t v) { return v & 0x00FF00FF; }
constexpr uint32_t a32_add_halves(uint32_t n, uint32_t v) { return A32Lanes<kA32Halves>::add(n, v); }

// ---- order of bytes, packing. The tool shifts m before
constexpr uint32_t a32_rev(uint32_t v) { return __builtin_bswap32(v); }
constexpr uint32_t a32_rev16(uint32_t v) { return (v & 0x00FF00FF) << 8 | (v >> 8 & 0x00FF00FF); }
constexpr uint32_t a32_revsh(uint32_t v) { return a32_sxth(a32_rev16(v)); }
constexpr uint32_t a32_pkhbt(uint32_t n, uint32_t m) { return (n & 0x0000FFFF) | (m & 0xFFFF0000); }
constexpr uint32_t a32_pkhtb(uint32_t n, uint32_t m) { return (n & 0xFFFF0000) | (m & 0x0000FFFF); }

// ---- saturation to a width: 1 to 32 bits signed, 0 to 31 unsigned (of a signed number)
constexpr uint32_t a32_ssat(uint32_t v, uint32_t bits, uint32_t& q) {
    const int32_t top = int32_t((1u << (bits - 1)) - 1), value = int32_t(v);
    if (value > top) { q = 1; return uint32_t(top); }
    if (value < -top - 1) { q = 1; return uint32_t(-top - 1); }
    return v;
}
constexpr uint32_t a32_usat(uint32_t v, uint32_t bits, uint32_t& q) {
    const uint32_t top = (1u << bits) - 1;
    if (int32_t(v) < 0) { q = 1; return 0; }
    if (v > top) { q = 1; return top; }
    return v;
}
constexpr uint32_t a32_ssat16(uint32_t v, uint32_t bits, uint32_t& q) { return a32_halves(a32_ssat(uint32_t(a32_low(v)), bits, q), a32_ssat(uint32_t(a32_high(v)), bits, q)); }
constexpr uint32_t a32_usat16(uint32_t v, uint32_t bits, uint32_t& q) { return a32_halves(a32_usat(uint32_t(a32_low(v)), bits, q), a32_usat(uint32_t(a32_high(v)), bits, q)); }

// ---- the sum of what four pairs of bytes differ by
constexpr uint32_t a32_usad8(uint32_t n, uint32_t m) {
    const uint32_t apart = a32_uqsub8(n, m) | a32_uqsub8(m, n), pairs = (apart & 0x00FF00FF) + (apart >> 8 & 0x00FF00FF);
    return (pairs & 0xFFFF) + (pairs >> 16);
}

// ---- dual multiplication: low by low and high by high. For the forms with x the tool turns m by 16 before
constexpr int64_t a32_dual_sum(uint32_t n, uint32_t m) { return int64_t(a32_low(n) * a32_low(m)) + a32_high(n) * a32_high(m); }
constexpr int64_t a32_dual_difference(uint32_t n, uint32_t m) { return int64_t(a32_low(n) * a32_low(m)) - a32_high(n) * a32_high(m); }
constexpr uint32_t a32_word_of(int64_t sum, uint32_t& q) { if (sum != int32_t(sum)) q = 1; return uint32_t(sum); }                     // what is left of it, not its limit
constexpr uint32_t a32_smuad(uint32_t n, uint32_t m, uint32_t& q) { return a32_word_of(a32_dual_sum(n, m), q); }                       // too much for 0x8000 four times alone
constexpr uint32_t a32_smusd(uint32_t n, uint32_t m) { return uint32_t(a32_dual_difference(n, m)); }                                   // always fits
constexpr uint32_t a32_smlad(uint32_t n, uint32_t m, uint32_t a, uint32_t& q) { return a32_word_of(a32_dual_sum(n, m) + int32_t(a), q); }
constexpr uint32_t a32_smlsd(uint32_t n, uint32_t m, uint32_t a, uint32_t& q) { return a32_word_of(a32_dual_difference(n, m) + int32_t(a), q); }
constexpr uint64_t a32_smlald(uint32_t n, uint32_t m, uint64_t a) { return a + uint64_t(a32_dual_sum(n, m)); }
constexpr uint64_t a32_smlsld(uint32_t n, uint32_t m, uint64_t a) { return a + uint64_t(a32_dual_difference(n, m)); }

// ---- the upper half of a product, or of (a << 32) plus or minus it. `round` is 0, or 0x80000000 for the forms with r
constexpr uint32_t a32_smmla(uint32_t n, uint32_t m, uint32_t a, uint32_t round) {
    return uint32_t(((uint64_t(a) << 32) + uint64_t(int64_t(int32_t(n)) * int32_t(m)) + round) >> 32);
}
constexpr uint32_t a32_smmls(uint32_t n, uint32_t m, uint32_t a, uint32_t round) {
    return uint32_t(((uint64_t(a) << 32) - uint64_t(int64_t(int32_t(n)) * int32_t(m)) + round) >> 32);
}
constexpr uint32_t a32_smmul(uint32_t n, uint32_t m, uint32_t round) { return a32_smmla(n, m, 0, round); }
constexpr uint64_t a32_umaal(uint32_t n, uint32_t m, uint32_t a, uint32_t b) { return uint64_t(n) * m + a + b; }                       // 2^64 - 1 at most

// ---- exclusive access. The load remembers the address, the size and the value; the store is a compare-and-swap of that value, and answers 0 when it was made, 1 when not.
// The console watches the memory, and refuses also when somebody wrote the same value again in between: no program can want to know. What is remembered is the context's,
// so threads that switch in between do not disturb each other, and a store uses it up whether it is made or not.
template <A32Memory model, class T> inline T a32_ldrex(A32Context& c, uint8_t* base, uint32_t a) {
    T v;
    if constexpr (model == A32Memory::Flat) v = __atomic_load_n(reinterpret_cast<const T*>(base + a), __ATOMIC_ACQUIRE);
    else if constexpr (sizeof(T) == 8) v = a32_load<model, uint32_t>(c, base, a) | T(a32_load<model, uint32_t>(c, base, a + 4)) << 32;
    else v = T(a32_load<model, T>(c, base, a));
    c.exclusive_address = a;
    c.exclusive_bytes = sizeof(T);
    c.exclusive_value = v;
    return v;
}
template <A32Memory model, class T> inline uint32_t a32_strex(A32Context& c, uint8_t* base, uint32_t a, T v) {
    const bool mine = c.exclusive_bytes == sizeof(T) && c.exclusive_address == a;
    c.exclusive_bytes = 0;
    if (!mine) return 1;
    if constexpr (model == A32Memory::Flat) {
        T expected = T(c.exclusive_value);
        return !__atomic_compare_exchange_n(reinterpret_cast<T*>(base + a), &expected, v, false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
    } else {                                                    // one processor, and nothing comes between two instructions
        if constexpr (sizeof(T) == 8) {
            a32_store<model, uint32_t>(c, base, a, uint32_t(v));
            a32_store<model, uint32_t>(c, base, a + 4, uint32_t(v >> 32));
        } else a32_store<model, T>(c, base, a, v);
        return 0;
    }
}

// The barriers of the ARMv6 are writes to coprocessor 15, and the only ones that a program in user mode may make: c7, c10, 4 (every access is done), c7, c10, 5 (the order
// of accesses) and c7, c5, 4 (instructions are read anew). A console's coprocessor_write asks here first. False: something else, which it answers itself.
inline bool a32_barrier(uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) {
    if (cp != 15 || op1 != 0 || crn != 7) return false;
    if (crm == 5 && op2 == 4) return true;
    if (crm != 10 || (op2 != 4 && op2 != 5)) return false;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    return true;
}

// ---- the processor's state: cps, srs, rfe. Programs of the Nintendo 3DS run in user mode, where cps does nothing and nobody writes the other two
inline void a32_change_state(A32Context& c, uint32_t clear, uint32_t set) { a32_set_status(c, (c.mode & ~clear) | set, 1); }           // of the mode and the interrupt masks
// r13 of a mode, which may not be the one that runs.
inline uint32_t& a32_stack_of(A32Context& c, uint32_t mode) {
    constexpr auto bank = [](uint32_t m) -> uint32_t {
        switch (m & kModeBits) {
            case kModeFiq: return kBankFiq;
            case kModeIrq: return kBankIrq;
            case kModeSupervisor: return kBankSupervisor;
            case kModeAbort: return kBankAbort;
            case kModeUndefined: return kBankUndefined;
            default: return kBankUser;
        }
    };
    return bank(mode) == bank(c.mode) ? c.r[13] : c.bank_r13_r14[bank(mode)][0];
}
// srs: r14 and the saved status register of this mode onto the stack of `mode`. The first of the two words is `offset` bytes from its r13, which then moves by `moves`.
template <A32Memory model> inline void a32_store_return_state(A32Context& c, uint8_t* base, uint32_t mode, int32_t offset, int32_t moves) {
    const uint32_t link = c.r[14], status = a32_saved_status(c);
    uint32_t& sp = a32_stack_of(c, mode);
    const uint32_t a = sp + uint32_t(offset);
    a32_st32<model>(c, base, a, link);
    a32_st32<model>(c, base, a + 4, status);
    sp += uint32_t(moves);
}
// rfe: the other way round, from two words at `a` into c.r[15] and the status register. Then the console is told, as after `movs pc, lr`.
template <A32Memory model> inline void a32_load_return_state(A32Context& c, uint8_t* base, uint32_t a) {
    const uint32_t to = a32_ld32<model>(c, base, a), status = a32_ld32<model>(c, base, a + 4);
    a32_set_status(c, status, 15);
    c.r[15] = status >> 5 & 1 ? to | 1 : to & ~3u;
    if (c.host->exception_return) c.host->exception_return(c, base);
}

}  // namespace nue::legacy::arm

// ---- in generated code. An exclusive access at an address that is no multiple of its size is a data abort on the console, whatever it allows for others: `here` stops
#define A32_ALIGNED(address, bytes, here) \
    do { if ((address) & ((bytes) - 1u)) [[unlikely]] { c.host->stop(c, A32_NS::A32Stop::BadAlignment, here, address); return; } } while (0)
#define A32_LDREX(a) A32_NS::a32_ldrex<A32_M, uint32_t>(c, base, a)
#define A32_LDREXB(a) A32_NS::a32_ldrex<A32_M, uint8_t>(c, base, a)
#define A32_LDREXH(a) A32_NS::a32_ldrex<A32_M, uint16_t>(c, base, a)
#define A32_LDREXD(a) A32_NS::a32_ldrex<A32_M, uint64_t>(c, base, a)                       // the word at the address is the low one
#define A32_STREX(a, v) A32_NS::a32_strex<A32_M, uint32_t>(c, base, a, v)
#define A32_STREXB(a, v) A32_NS::a32_strex<A32_M, uint8_t>(c, base, a, uint8_t(v))
#define A32_STREXH(a, v) A32_NS::a32_strex<A32_M, uint16_t>(c, base, a, uint16_t(v))
#define A32_STREXD(a, v) A32_NS::a32_strex<A32_M, uint64_t>(c, base, a, v)
#define A32_CLREX() (void)(c.exclusive_bytes = 0)
#define A32_WAIT() (void)(c.budget = 0)                                                     // yield, wfe, wfi: the next A32_POLL lets others run
#define A32_CPS(clear, set) A32_NS::a32_change_state(c, clear, set)
#define A32_SRS(mode, offset, moves) A32_NS::a32_store_return_state<A32_M>(c, base, mode, offset, moves)
#define A32_RFE(a) do { A32_NS::a32_load_return_state<A32_M>(c, base, a); return; } while (0)
