// Guest memory for recompiled 32-bit code. Two models, chosen for each program by the tool's option `memory`:
//   pages   Game Boy Advance and Nintendo DS. An address below 256 MiB is looked up in the context's table of 16 KiB pages (mirrors are entries that point to the same
//           place); a null entry, and everything above, goes to host->read and host->write: hardware registers, read-only memory, pages somebody watches
//   flat    Nintendo 3DS: base + address, in an ArenaMemory. Accesses are relaxed atomics, so that threads see each other's stores and none is made twice
// Guest and host are little-endian. `arch` is the architecture (4, 5, 6): the processors differ in what an address does that is not a multiple of the size.
//
// Templates on both, and not macros or inline functions that read a macro: programs of different processors are linked into one executable.
#pragma once
#include "nue_legacy/arm/a32/alu.h"
#include "nue_legacy/arm/a32/context.h"

#include <cstring>

namespace nue::legacy::arm {

enum class A32Memory { Pages, Flat };

template <A32Memory model, class T> inline uint32_t a32_load(A32Context& c, uint8_t* base, uint32_t a) {
    if constexpr (model == A32Memory::Flat) {
        return __atomic_load_n(reinterpret_cast<const T*>(base + a), __ATOMIC_RELAXED);
    } else {
        if (a < kA32PagedBytes) [[likely]] {
            if (const uint8_t* page = c.read_pages[a >> kA32PageShift]) [[likely]] {
                T v;
                std::memcpy(&v, page + (a & (kA32PageBytes - 1)), sizeof v);
                return v;
            }
        }
        return T(c.host->read(c, a, uint32_t(sizeof(T))));
    }
}
template <A32Memory model, class T> inline void a32_store(A32Context& c, uint8_t* base, uint32_t a, uint32_t value) {
    if constexpr (model == A32Memory::Flat) {
        __atomic_store_n(reinterpret_cast<T*>(base + a), T(value), __ATOMIC_RELAXED);
    } else {
        const T v = T(value);
        if (a < kA32PagedBytes) [[likely]] {
            if (uint8_t* page = c.write_pages[a >> kA32PageShift]) [[likely]] {
                std::memcpy(page + (a & (kA32PageBytes - 1)), &v, sizeof v);
                return;
            }
        }
        c.host->write(c, a, v, uint32_t(sizeof(T)));
    }
}

// Words of block and doubleword transfers: the low two bits of the address do not count.
template <A32Memory m> inline uint32_t a32_ld32(A32Context& c, uint8_t* base, uint32_t a) { return a32_load<m, uint32_t>(c, base, a & ~3u); }
template <A32Memory m> inline void a32_st32(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) { a32_store<m, uint32_t>(c, base, a & ~3u, v); }

// ldr: before ARMv6 the aligned word, rotated so that the addressed byte is the lowest.
template <A32Memory m, int arch> inline uint32_t a32_ldr(A32Context& c, uint8_t* base, uint32_t a) {
    if constexpr (arch >= 6) return a32_load<m, uint32_t>(c, base, a);
    else return a32_ror(a32_load<m, uint32_t>(c, base, a & ~3u), (a & 3) * 8);
}
template <A32Memory m, int arch> inline void a32_str(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) { a32_store<m, uint32_t>(c, base, arch >= 6 ? a : a & ~3u, v); }
template <A32Memory m> inline uint32_t a32_ldrb(A32Context& c, uint8_t* base, uint32_t a) { return a32_load<m, uint8_t>(c, base, a); }
template <A32Memory m> inline uint32_t a32_ldrsb(A32Context& c, uint8_t* base, uint32_t a) { return uint32_t(int32_t(int8_t(a32_load<m, uint8_t>(c, base, a)))); }
template <A32Memory m> inline void a32_strb(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) { a32_store<m, uint8_t>(c, base, a, v); }
// Halfwords at an odd address: ARMv4 loads the aligned one and rotates it (ldrh) or keeps its upper byte (ldrsh), ARMv5 loads the aligned halfword, ARMv6 what is there.
template <A32Memory m, int arch> inline uint32_t a32_ldrh(A32Context& c, uint8_t* base, uint32_t a) {
    if constexpr (arch >= 6) return a32_load<m, uint16_t>(c, base, a);
    const uint32_t v = a32_load<m, uint16_t>(c, base, a & ~1u);
    return arch == 4 ? a32_ror(v, (a & 1) * 8) : v;
}
template <A32Memory m, int arch> inline uint32_t a32_ldrsh(A32Context& c, uint8_t* base, uint32_t a) {
    const int32_t v = int16_t(a32_load<m, uint16_t>(c, base, arch >= 6 ? a : a & ~1u));
    if constexpr (arch == 4) if (a & 1) return uint32_t(v >> 8);
    return uint32_t(v);
}
template <A32Memory m, int arch> inline void a32_strh(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) { a32_store<m, uint16_t>(c, base, arch >= 6 ? a : a & ~1u, v); }

// swp, swpb: one exchange that nothing comes between.
template <A32Memory m, int arch> inline uint32_t a32_swp(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) {
    if constexpr (m == A32Memory::Flat) return a32_ror(__atomic_exchange_n(reinterpret_cast<uint32_t*>(base + (a & ~3u)), v, __ATOMIC_SEQ_CST), arch >= 6 ? 0 : (a & 3) * 8);
    const uint32_t old = a32_ldr<m, arch>(c, base, a);
    a32_store<m, uint32_t>(c, base, a & ~3u, v);
    return old;
}
template <A32Memory m> inline uint32_t a32_swpb(A32Context& c, uint8_t* base, uint32_t a, uint32_t v) {
    if constexpr (m == A32Memory::Flat) return __atomic_exchange_n(base + a, uint8_t(v), __ATOMIC_SEQ_CST);
    const uint32_t old = a32_load<m, uint8_t>(c, base, a);
    a32_store<m, uint8_t>(c, base, a, v);
    return old;
}

}  // namespace nue::legacy::arm
