// Vector loads and stores. Part of altivec.h; the generated code uses the macros at the end.
//
// Guest memory is reached in aligned blocks of 16 bytes at base + address, so base is a multiple of 16. As for a scalar access (memory.h): what lies at or above
// PPC_SLOW_ABOVE goes to the hooks, 8 bytes at a time, single elements in their own size; with PPC_ORDERED_MEMORY a load acquires and a store releases. A block is read each
// time the guest says so (volatile): the compiler must not keep it across the relaxed accesses of other threads' data.
//
// lvlx and lvrx load the two parts of 16 bytes that lie across two blocks, and vor joins them; stvlx and stvrx store them. The recompiler finds such pairs
// (recomp/vector_pairs.cpp) and writes the joined forms, which are one access of the host.
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"
#include "nue_legacy/ppc/memory.h"

#include <atomic>

namespace nue::legacy::ppc {

typedef uint8_t PPCLanesAnywhere __attribute__((vector_size(16), aligned(1)));                               // not aligned

// From the order of memory to that of a register, and back.
inline PPCVec ppc_vturn(PPCVec v) { return __builtin_shufflevector(v.v, v.v, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0); }

// ---- through the hooks
template <class C> [[gnu::noinline, gnu::cold]] PPCVec ppc_vslow_load(C& ctx, uint8_t* base, uint32_t block) {
    const uint64_t first = ctx.hooks->load(ctx, base, block, 8), second = ctx.hooks->load(ctx, base, block + 8, 8);
    return PPCLanesU64{second, first};
}
template <class C> [[gnu::noinline, gnu::cold]] void ppc_vslow_store(C& ctx, uint8_t* base, uint32_t block, PPCVec v) {
    ctx.hooks->store(ctx, base, block, v.u64()[1], 8);
    ctx.hooks->store(ctx, base, block + 8, v.u64()[0], 8);
}

// ---- whole blocks: lvx, stvx. The lower four bits of the address do not count.
template <uint32_t Slow, bool Ordered, class C> inline PPCVec ppc_vload(C& ctx, uint8_t* base, uint32_t address) {
    const uint32_t block = address & ~15u;
    if constexpr (Slow != 0)
        if (block >= Slow) [[unlikely]] return ppc_vslow_load(ctx, base, block);
    const PPCVec v = PPCLanesU8(*reinterpret_cast<const volatile PPCLanesU8*>(base + block));
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_acquire);
    return ppc_vturn(v);
}
template <uint32_t Slow, bool Ordered, class C> inline void ppc_vstore(C& ctx, uint8_t* base, uint32_t address, PPCVec v) {
    const uint32_t block = address & ~15u;
    if constexpr (Slow != 0)
        if (block >= Slow) [[unlikely]] return ppc_vslow_store(ctx, base, block, v);
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_release);
    *reinterpret_cast<volatile PPCLanesU8*>(base + block) = ppc_vturn(v).v;
}

// ---- one element: lvebx, stvebx and their like. It lies in the register where it lies in its block. A load leaves the other elements open; they get what is around it, as in
// the processor, but a hook is asked for the element alone.
template <class T> inline uint32_t ppc_vlane(uint32_t address) { return (15 - (address & 15)) / uint32_t(sizeof(T)); }
template <class T, uint32_t Slow, bool Ordered, class C> inline PPCVec ppc_vload_element(C& ctx, uint8_t* base, uint32_t address) {
    if constexpr (Slow != 0)
        if (address >= Slow) [[unlikely]] {
            typedef T Lanes __attribute__((vector_size(16)));
            address &= ~uint32_t(sizeof(T) - 1);
            Lanes v = {};
            v[ppc_vlane<T>(address)] = T(ctx.hooks->load(ctx, base, address, uint32_t(sizeof(T))));
            return v;
        }
    return ppc_vload<Slow, Ordered>(ctx, base, address);
}
template <class T, uint32_t Slow, bool Ordered, class C> inline void ppc_vstore_element(C& ctx, uint8_t* base, uint32_t address, PPCVec v) {
    typedef T Lanes __attribute__((vector_size(16)));
    address &= ~uint32_t(sizeof(T) - 1);
    const Lanes lanes = (Lanes)v.v;
    ppc_store<T, Slow, Ordered>(ctx, base, address, lanes[ppc_vlane<T>(address)]);
}

// ---- the numbers with which vperm moves bytes: lvsl begins with address & 15, lvsr with 16 less that
alignas(64) inline constexpr uint8_t kPpcVCount[32] = {31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
inline PPCVec ppc_vfrom(const uint8_t* at) { return PPCLanesU8(*reinterpret_cast<const PPCLanesAnywhere*>(at)); }
inline PPCVec ppc_vcount_left(uint32_t address) { return ppc_vfrom(kPpcVCount + 16 - (address & 15)); }
inline PPCVec ppc_vcount_right(uint32_t address) { return ppc_vfrom(kPpcVCount + (address & 15)); }

// ---- parts of a block. lvlx: from the address to the end of its block, into the first bytes of the register. lvrx: from the start of the block to the address, into the last ones.
// The rest becomes 0. A window onto the numbers of a turned block, with nothing on either side.
alignas(64) inline constexpr uint8_t kPpcVPart[48] = {
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 15,   14,   13,   12,   11,   10,   9,    8,
    7,    6,    5,    4,    3,    2,    1,    0,    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
// Joined: the recompiler knows that a joined load follows, which reads these bytes again. The compiler may drop this one.
template <uint32_t Slow, bool Ordered, bool Joined, class C> inline PPCVec ppc_vload_part(C& ctx, uint8_t* base, uint32_t address, bool left) {
    const uint32_t from = address & 15, block = address & ~15u;
    const PPCVec part = ppc_vfrom(kPpcVPart + (left ? 16 : 32) - from);
    PPCVec v = part;
    if constexpr (Slow != 0)
        if (block >= Slow) [[unlikely]] {
            if (left || from != 0) v = ppc_vturn(ppc_vslow_load(ctx, base, block));
            return simde_mm_shuffle_epi8(v.i(), part.i());
        }
    // lvrx of an aligned address loads nothing, and perhaps there is no memory: then it takes nothing from a table instead.
    const uint8_t* const at = left || from != 0 ? base + block : kPpcVPart;
    if constexpr (Joined) v = *reinterpret_cast<const PPCLanesU8*>(at);
    else v = PPCLanesU8(*reinterpret_cast<const volatile PPCLanesU8*>(at));
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_acquire);
    return simde_mm_shuffle_epi8(v.i(), part.i());
}
// lvlx at `left` and lvrx at `right`, whose results are a and b, joined. Nearly always the addresses are 16 apart; often the compiler sees it, and then nothing is left of a and b.
template <uint32_t Slow, bool Ordered, class C> [[gnu::always_inline]] inline PPCVec ppc_vload_joined(C&, uint8_t* base, uint32_t left, uint32_t right, PPCVec a, PPCVec b) {
    if (right != left + 16 || (Slow != 0 && right > Slow)) [[unlikely]] return a.v | b.v;
    const PPCVec v = PPCLanesU8(*reinterpret_cast<const volatile PPCLanesAnywhere*>(base + left));
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_acquire);
    return ppc_vturn(v);
}

inline void ppc_copy_bytes(uint8_t* to, const uint8_t* from, uint32_t n) {                                   // up to 16, and no byte beside them
    if (n >= 8) { std::memcpy(to, from, 8); std::memcpy(to + n - 8, from + n - 8, 8); }
    else if (n >= 4) { std::memcpy(to, from, 4); std::memcpy(to + n - 4, from + n - 4, 4); }
    else for (uint32_t k = 0; k < n; ++k) to[k] = from[k];
}
// stvlx: the first bytes of the register, from the address to the end of its block. stvrx: the last ones, from the start of the block to the address.
template <uint32_t Slow, bool Ordered, class C> [[gnu::noinline]] void ppc_vstore_part(C& ctx, uint8_t* base, uint32_t address, PPCVec v, bool left) {
    const uint32_t from = address & 15, n = left ? 16 - from : from, first = left ? 0 : 16 - from;
    if (!left) address -= from;
    alignas(16) uint8_t bytes[16];
    const PPCVec turned = ppc_vturn(v);
    std::memcpy(bytes, &turned, sizeof bytes);
    if constexpr (Slow != 0)
        if (address >= Slow) [[unlikely]] {
            for (uint32_t k = 0; k < n; ++k) ctx.hooks->store(ctx, base, address + k, bytes[first + k], 1);
            return;
        }
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_release);
    ppc_copy_bytes(base + address, bytes + first, n);
}
template <uint32_t Slow, bool Ordered, class C> [[gnu::always_inline]] inline void ppc_vstore_joined(C& ctx, uint8_t* base, uint32_t left, uint32_t right, PPCVec v) {
    if (right != left + 16 || (Slow != 0 && right > Slow)) [[unlikely]] {
        ppc_vstore_part<Slow, Ordered>(ctx, base, left, v, true);
        ppc_vstore_part<Slow, Ordered>(ctx, base, right, v, false);
        return;
    }
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_release);
    *reinterpret_cast<volatile PPCLanesAnywhere*>(base + left) = ppc_vturn(v).v;
}

}  // namespace nue::legacy::ppc

#define PPC_GUEST_VLX(a) ::nue::legacy::ppc::ppc_vload<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_GUEST_VSTX(a, v) ::nue::legacy::ppc::ppc_vstore<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), v)
// lvebx, lvehx, lvewx and the stores: type is uint8_t, uint16_t or uint32_t
#define PPC_GUEST_VLEX(type, a) ::nue::legacy::ppc::ppc_vload_element<type, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a))
#define PPC_GUEST_VSTEX(type, a, v) ::nue::legacy::ppc::ppc_vstore_element<type, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), v)
#define PPC_GUEST_VLLX(a) ::nue::legacy::ppc::ppc_vload_part<PPC_SLOW_ABOVE, PPC_ORDERED, false>(ctx, base, uint32_t(a), true)
#define PPC_GUEST_VLRX(a) ::nue::legacy::ppc::ppc_vload_part<PPC_SLOW_ABOVE, PPC_ORDERED, false>(ctx, base, uint32_t(a), false)
#define PPC_GUEST_VSTLX(a, v) ::nue::legacy::ppc::ppc_vstore_part<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), v, true)
#define PPC_GUEST_VSTRX(a, v) ::nue::legacy::ppc::ppc_vstore_part<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), v, false)
// The two halves of a pair, and the pair. left and right are the addresses of the lvlx and the lvrx (stvlx, stvrx), a and b what they loaded.
#define PPC_GUEST_VLLX_JOINED(a) ::nue::legacy::ppc::ppc_vload_part<PPC_SLOW_ABOVE, PPC_ORDERED, true>(ctx, base, uint32_t(a), true)
#define PPC_GUEST_VLRX_JOINED(a) ::nue::legacy::ppc::ppc_vload_part<PPC_SLOW_ABOVE, PPC_ORDERED, true>(ctx, base, uint32_t(a), false)
#define PPC_GUEST_VJOIN(left, right, a, b) ::nue::legacy::ppc::ppc_vload_joined<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(left), uint32_t(right), a, b)
#define PPC_GUEST_VSTORE_JOINED(left, right, v) ::nue::legacy::ppc::ppc_vstore_joined<PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(left), uint32_t(right), v)
