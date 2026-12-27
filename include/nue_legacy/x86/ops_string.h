// Helpers of generated code: movs stos lods cmps scas ins outs, alone and repeated. T is the element, A the size of the address (32, or 16 with the prefix 67: si, di, cx).
// `segment` is the base of the source's segment, 0 or ctx.fs_base; the destination's is always es.
//
// A repeated instruction works element by element, and the difference shows: `rep movsb` onto an address one above its source fills memory with a byte. Whole blocks
// move at once only where nothing can tell: both ends plain memory (or its second view) and no element read after it was written. Hardware gets one element at a time.
// The registers in ctx are current before each access of hardware. With ecx 0 nothing happens, and the flags stay.
//
// The loops are functions of their own, away from the flags of the caller; what compares returns the last pair, and the flags are computed in the caller.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

template <unsigned A> X86_INLINE uint32_t x86_index(const X86Reg& r) { return A == 16 ? r.u16 : r.u32; }
template <unsigned A> X86_INLINE void x86_advance(X86Reg& r, uint32_t by) {
    if constexpr (A == 16) r.u16 = uint16_t(r.u16 + by);
    else r.u32 += by;
}
template <class T> X86_INLINE uint32_t x86_string_step(const X86Context& ctx) { return ctx.eflags & X86_DF ? 0u - uint32_t(sizeof(T)) : uint32_t(sizeof(T)); }

// ---- one element
template <class T, unsigned A> X86_INLINE void x86_movs(X86Context& ctx, uint8_t* base, uint32_t segment) {
    const uint32_t step = x86_string_step<T>(ctx);
    x86_store<T>(ctx, base, x86_index<A>(ctx.edi), x86_load<T>(ctx, base, segment + x86_index<A>(ctx.esi)));
    x86_advance<A>(ctx.esi, step);
    x86_advance<A>(ctx.edi, step);
}
template <class T, unsigned A> X86_INLINE void x86_stos(X86Context& ctx, uint8_t* base) {
    x86_store<T>(ctx, base, x86_index<A>(ctx.edi), x86_accumulator<T>(ctx));
    x86_advance<A>(ctx.edi, x86_string_step<T>(ctx));
}
template <class T, unsigned A> X86_INLINE void x86_lods(X86Context& ctx, uint8_t* base, uint32_t segment) {
    x86_set_accumulator<T>(ctx, x86_load<T>(ctx, base, segment + x86_index<A>(ctx.esi)));
    x86_advance<A>(ctx.esi, x86_string_step<T>(ctx));
}
template <uint32_t N, class T, unsigned A> X86_INLINE void x86_cmps(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t segment) {
    const T a = x86_load<T>(ctx, base, segment + x86_index<A>(ctx.esi));
    const T b = x86_load<T>(ctx, base, x86_index<A>(ctx.edi));
    const uint32_t step = x86_string_step<T>(ctx);
    x86_advance<A>(ctx.esi, step);
    x86_advance<A>(ctx.edi, step);
    x86_sub<N, T>(f, a, b);
}
template <uint32_t N, class T, unsigned A> X86_INLINE void x86_scas(X86Flags& f, X86Context& ctx, uint8_t* base) {
    const T b = x86_load<T>(ctx, base, x86_index<A>(ctx.edi));
    x86_advance<A>(ctx.edi, x86_string_step<T>(ctx));
    x86_sub<N, T>(f, x86_accumulator<T>(ctx), b);
}
template <class T, unsigned A> X86_INLINE void x86_ins(X86Context& ctx, uint8_t* base) {
    x86_store<T>(ctx, base, x86_index<A>(ctx.edi), T(ctx.machine->port_in(ctx, ctx.edx.u16, sizeof(T))));
    x86_advance<A>(ctx.edi, x86_string_step<T>(ctx));
}
template <class T, unsigned A> X86_INLINE void x86_outs(X86Context& ctx, uint8_t* base, uint32_t segment) {
    ctx.machine->port_out(ctx, ctx.edx.u16, sizeof(T), x86_load<T>(ctx, base, segment + x86_index<A>(ctx.esi)));
    x86_advance<A>(ctx.esi, x86_string_step<T>(ctx));
}

// ---- repeated
// How many of the next `wanted` elements from `address`, upwards or downwards, are plain memory, and where the first is. 0: hardware, or the end of the address space.
struct X86Run { uint8_t* host; uint32_t elements; };
template <class T> X86_INLINE X86Run x86_run(uint8_t* base, uint32_t address, uint32_t wanted, bool down) {
    uint64_t begin = 0, end = uint64_t(1) << 32;
    uint8_t* host = base + address;
#ifdef X86_HIGH
    end = X86_HIGH;
#ifdef X86_ALIAS
    if (address - X86_ALIAS < X86_ALIAS_SIZE) { begin = X86_ALIAS; end = begin + X86_ALIAS_SIZE; host = base + uint32_t(address - X86_ALIAS + X86_ALIAS_TO); }
#endif
#endif
    if (uint64_t(address) + sizeof(T) > end) return {host, 0};
    const uint64_t fit = down ? (address - begin) / sizeof(T) + 1 : (end - address) / sizeof(T);
    return {host, uint32_t(fit < wanted ? fit : wanted)};
}

template <class T> void x86_move_run(uint8_t* to, const uint8_t* from, uint32_t n, bool down) {
    const size_t bytes = size_t(n) * sizeof(T);
    // Copied as a whole, the bytes come out the same if no element is written before it is read: the destination lies behind the source in the direction of the walk,
    // or the two do not meet.
    if (!down && (to <= from || to >= from + bytes)) { std::memmove(to, from, bytes); return; }
    if (down && (to >= from || to + bytes <= from)) { std::memmove(to + sizeof(T) - bytes, from + sizeof(T) - bytes, bytes); return; }
    const ptrdiff_t step = down ? -ptrdiff_t(sizeof(T)) : ptrdiff_t(sizeof(T));
    for (ptrdiff_t at = 0; n; --n, at += step) {
        T v;
        std::memcpy(&v, from + at, sizeof(T));
        std::memcpy(to + at, &v, sizeof(T));
    }
}
template <class T> void x86_fill_run(uint8_t* to, T v, uint32_t n, bool down) {
    if (down) to -= size_t(n - 1) * sizeof(T);
    if constexpr (sizeof(T) == 1) std::memset(to, v, n);
    else for (size_t at = 0; at < size_t(n) * sizeof(T); at += sizeof(T)) std::memcpy(to + at, &v, sizeof(T));
}

template <class T, unsigned A> [[gnu::noinline]] void x86_rep_movs(X86Context& ctx, uint8_t* base, uint32_t segment) {
    while (x86_index<A>(ctx.ecx)) {
        if constexpr (A == 32) {
            const bool down = ctx.eflags & X86_DF;
            const X86Run to = x86_run<T>(base, ctx.edi.u32, ctx.ecx.u32, down), from = x86_run<T>(base, segment + ctx.esi.u32, to.elements, down);
            if (const uint32_t n = from.elements) {
                x86_move_run<T>(to.host, from.host, n, down);
                const uint32_t by = n * x86_string_step<T>(ctx);
                ctx.esi.u32 += by;
                ctx.edi.u32 += by;
                ctx.ecx.u32 -= n;
                continue;
            }
        }
        x86_movs<T, A>(ctx, base, segment);
        x86_advance<A>(ctx.ecx, uint32_t(-1));
    }
}
template <class T, unsigned A> [[gnu::noinline]] void x86_rep_stos(X86Context& ctx, uint8_t* base) {
    while (x86_index<A>(ctx.ecx)) {
        if constexpr (A == 32) {
            const bool down = ctx.eflags & X86_DF;
            const X86Run to = x86_run<T>(base, ctx.edi.u32, ctx.ecx.u32, down);
            if (to.elements) {
                x86_fill_run<T>(to.host, x86_accumulator<T>(ctx), to.elements, down);
                ctx.edi.u32 += to.elements * x86_string_step<T>(ctx);
                ctx.ecx.u32 -= to.elements;
                continue;
            }
        }
        x86_stos<T, A>(ctx, base);
        x86_advance<A>(ctx.ecx, uint32_t(-1));
    }
}
template <class T, unsigned A> [[gnu::noinline]] void x86_rep_lods(X86Context& ctx, uint8_t* base, uint32_t segment) {
    for (; x86_index<A>(ctx.ecx); x86_advance<A>(ctx.ecx, uint32_t(-1))) x86_lods<T, A>(ctx, base, segment);
}
template <class T, unsigned A> [[gnu::noinline]] void x86_rep_ins(X86Context& ctx, uint8_t* base) {
    for (; x86_index<A>(ctx.ecx); x86_advance<A>(ctx.ecx, uint32_t(-1))) x86_ins<T, A>(ctx, base);
}
template <class T, unsigned A> [[gnu::noinline]] void x86_rep_outs(X86Context& ctx, uint8_t* base, uint32_t segment) {
    for (; x86_index<A>(ctx.ecx); x86_advance<A>(ctx.ecx, uint32_t(-1))) x86_outs<T, A>(ctx, base, segment);
}

// repe (While = true) goes on while the elements are equal, repne while they differ. The last pair is compared too: ecx and the pointers are past it.
// A loop often has no end but the element it looks for (strlen starts with ecx = -1), so plain memory is known piece by piece and read element by element.
struct X86Pair { uint32_t a, b; bool any; };
template <class T, bool While, unsigned A> [[gnu::noinline]] X86Pair x86_rep_cmps_loop(X86Context& ctx, uint8_t* base, uint32_t segment) {
    T a = 0, b = 0;
    bool any = false;
    while (x86_index<A>(ctx.ecx)) {
        any = true;
        const uint32_t step = x86_string_step<T>(ctx);
        uint32_t done = 1;
        X86Run second{}, first{};
        if constexpr (A == 32) {
            const bool down = ctx.eflags & X86_DF;
            second = x86_run<T>(base, ctx.edi.u32, ctx.ecx.u32, down);
            first = x86_run<T>(base, segment + ctx.esi.u32, second.elements, down);
        }
        if (first.elements) {
            const ptrdiff_t by = ptrdiff_t(int32_t(step));
            ptrdiff_t at = 0;
            for (done = 0; done < first.elements; at += by) {
                std::memcpy(&a, first.host + at, sizeof(T));
                std::memcpy(&b, second.host + at, sizeof(T));
                ++done;
                if ((a == b) != While) break;
            }
        } else {
            a = x86_load<T>(ctx, base, segment + x86_index<A>(ctx.esi));
            b = x86_load<T>(ctx, base, x86_index<A>(ctx.edi));
        }
        x86_advance<A>(ctx.esi, done * step);
        x86_advance<A>(ctx.edi, done * step);
        x86_advance<A>(ctx.ecx, 0u - done);
        if ((a == b) != While) break;
    }
    return {a, b, any};
}
template <class T, bool While, unsigned A> [[gnu::noinline]] X86Pair x86_rep_scas_loop(X86Context& ctx, uint8_t* base) {
    const T a = x86_accumulator<T>(ctx);
    T b = 0;
    bool any = false;
    while (x86_index<A>(ctx.ecx)) {
        any = true;
        const uint32_t step = x86_string_step<T>(ctx);
        uint32_t done = 1;
        X86Run run{};
        if constexpr (A == 32) run = x86_run<T>(base, ctx.edi.u32, ctx.ecx.u32, ctx.eflags & X86_DF);
        if (run.elements) {
            const ptrdiff_t by = ptrdiff_t(int32_t(step));
            ptrdiff_t at = 0;
            for (done = 0; done < run.elements; at += by) {
                std::memcpy(&b, run.host + at, sizeof(T));
                ++done;
                if ((a == b) != While) break;
            }
        } else b = x86_load<T>(ctx, base, x86_index<A>(ctx.edi));
        x86_advance<A>(ctx.edi, done * step);
        x86_advance<A>(ctx.ecx, 0u - done);
        if ((a == b) != While) break;
    }
    return {a, b, any};
}
template <uint32_t N, class T, bool While, unsigned A> X86_INLINE void x86_rep_cmps(X86Flags& f, X86Context& ctx, uint8_t* base, uint32_t segment) {
    const X86Pair last = x86_rep_cmps_loop<T, While, A>(ctx, base, segment);
    if (last.any) x86_sub<N, T>(f, T(last.a), T(last.b));
}
template <uint32_t N, class T, bool While, unsigned A> X86_INLINE void x86_rep_scas(X86Flags& f, X86Context& ctx, uint8_t* base) {
    const X86Pair last = x86_rep_scas_loop<T, While, A>(ctx, base);
    if (last.any) x86_sub<N, T>(f, T(last.a), T(last.b));
}

}  // namespace nue::legacy::x86
