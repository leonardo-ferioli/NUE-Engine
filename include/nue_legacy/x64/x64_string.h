// movs stos lods cmps scas with their repeat prefixes. Written with src/legacy/x64/recomp/emit_string.cpp (package x64-emit-memory-ops).
// Included by x64_context.h, after X64Context and x64_memory.h. What is there and how it differs from the processor: src/legacy/x64/recomp/notes/memory_ops.md.
//
//   T        the element: uint8_t, uint16_t, uint32_t or uint64_t
//   A        what addresses and the count are counted in: uint64_t, or uint32_t with the address size prefix (67). Then esi, edi and ecx are used, and writing them clears
//            their upper halves
//   segment  c.fs_base, c.gs_base or 0, added to the address of the source (rsi). The destination (rdi) has no segment
//
// A repeated copy is byte-exact, element after element in the direction of c.df: a destination a few bytes ahead of the source repeats a pattern, which decompressors
// rely on. On processors that do not keep the order of memory accesses (X64_ORDERED) the elements of a repeated copy or fill are in no order among themselves, as on the
// console, and a fence on each side orders them with everything around.
#ifndef NUE_LEGACY_X64_STRING_H
#define NUE_LEGACY_X64_STRING_H

template <class T> X64_INLINE void x64_set_accumulator(X64Context& c, T v) {           // al, ax, eax or rax
    if constexpr (sizeof(T) == 1) x64_set8(c.r[X64_RAX], v);
    else if constexpr (sizeof(T) == 2) x64_set16(c.r[X64_RAX], v);
    else c.r[X64_RAX] = v;
}
template <class T, class A> X64_INLINE A x64_string_step(const X64Context& c) { return c.df ? A(A(0) - A(sizeof(T))) : A(sizeof(T)); }

// ---------------------------------------------------------------------------------------------------- one element
template <class T, class A> X64_INLINE void x64_movs(X64Context& c, uint64_t segment) {
    const A from = A(c.r[X64_RSI]), to = A(c.r[X64_RDI]), step = x64_string_step<T, A>(c);
    X64_STORE(T, to, X64_LOAD(T, segment + from));
    c.r[X64_RSI] = A(from + step);
    c.r[X64_RDI] = A(to + step);
}
template <class T, class A> X64_INLINE void x64_stos(X64Context& c) {
    const A to = A(c.r[X64_RDI]);
    X64_STORE(T, to, T(c.r[X64_RAX]));
    c.r[X64_RDI] = A(to + x64_string_step<T, A>(c));
}
template <class T, class A> X64_INLINE void x64_lods(X64Context& c, uint64_t segment) {
    const A from = A(c.r[X64_RSI]);
    x64_set_accumulator<T>(c, X64_LOAD(T, segment + from));
    c.r[X64_RSI] = A(from + x64_string_step<T, A>(c));
}
template <class T, class A> X64_INLINE void x64_cmps(X64Context& c, uint64_t segment, uint32_t live) {       // the flags of [rsi] - [rdi]
    const A from = A(c.r[X64_RSI]), to = A(c.r[X64_RDI]), step = x64_string_step<T, A>(c);
    const T a = X64_LOAD(T, segment + from), b = X64_LOAD(T, to);
    c.r[X64_RSI] = A(from + step);
    c.r[X64_RDI] = A(to + step);
    x64_sub<T>(c, a, b, live);
}
template <class T, class A> X64_INLINE void x64_scas(X64Context& c, uint32_t live) {                         // the flags of rax - [rdi]
    const A to = A(c.r[X64_RDI]);
    const T b = X64_LOAD(T, to);
    c.r[X64_RDI] = A(to + x64_string_step<T, A>(c));
    x64_sub<T>(c, T(c.r[X64_RAX]), b, live);
}

// ---------------------------------------------------------------------------------------------------- copies and fills of a range
X64_INLINE void x64_string_fence(bool ordered) {
    if (!ordered) return;
#if X64_ORDERED
    __atomic_thread_fence(__ATOMIC_ACQ_REL);
#else
    __atomic_signal_fence(__ATOMIC_ACQ_REL);           // the processor keeps the order; this makes the compiler keep it, and costs no instruction
#endif
}

// The elements of a repeated instruction as one range of bytes that starts at `lowest`. False: an address wraps around on the way, which 32-bit ones can do (and a count
// that is nonsense always does); then the caller goes element by element.
template <class T, class A> X64_INLINE bool x64_string_range(A first, A count, bool down, A& lowest) {
    const A highest = A(~A(0));
    if (A(count - 1) > A(highest / A(sizeof(T)))) return false;
    const A span = A(A(count - 1) * A(sizeof(T)));     // from the first element to the last
    if (down ? first < span : first > A(highest - span)) return false;
    lowest = down ? A(first - span) : first;
    return true;
}

// What `rep movs` leaves with the direction flag clear: elements copied one after the other from the lowest address up.
template <class T> inline void x64_copy_up(uint8_t* to, const uint8_t* from, uint64_t bytes) {
    const uint64_t above = uint64_t(reinterpret_cast<uintptr_t>(to) - reinterpret_cast<uintptr_t>(from)), below = 0 - above;       // one of the two is the distance
    if (above >= bytes && below >= bytes) { std::memcpy(to, from, size_t(bytes)); return; }
    if (above < bytes && above >= sizeof(T)) {         // the bytes between the two addresses repeat: each round copies what the rounds before it left, twice as much
        for (uint64_t ready = above; bytes;) {
            const uint64_t n = ready < bytes ? ready : bytes;
            std::memcpy(to, from, size_t(n));
            to += n;
            bytes -= n;
            ready += n;
        }
        return;
    }
    if (above >= bytes)                                // the destination is lower: what a piece overwrites has been read already
        for (uint8_t piece[32]; bytes >= sizeof piece; to += sizeof piece, from += sizeof piece, bytes -= sizeof piece) {
            std::memcpy(piece, from, sizeof piece);
            std::memcpy(to, piece, sizeof piece);
        }
    for (T v; bytes; to += sizeof v, from += sizeof v, bytes -= sizeof v) {            // the rest; and all of it when an element overlaps its own copy
        std::memcpy(&v, from, sizeof v);
        std::memcpy(to, &v, sizeof v);
    }
}
// And with the flag set: from the highest address down. The pointers are the ends of the two ranges.
template <class T> inline void x64_copy_down(uint8_t* to, const uint8_t* from, uint64_t bytes) {
    const uint64_t below = uint64_t(reinterpret_cast<uintptr_t>(from) - reinterpret_cast<uintptr_t>(to)), above = 0 - below;
    if (above >= bytes && below >= bytes) { std::memcpy(to - bytes, from - bytes, size_t(bytes)); return; }
    if (below < bytes && below >= sizeof(T)) {
        for (uint64_t ready = below; bytes;) {
            const uint64_t n = ready < bytes ? ready : bytes;
            to -= n;
            std::memcpy(to, from - n, size_t(n));
            bytes -= n;
            ready += n;
        }
        return;
    }
    if (below >= bytes)                                // the destination is higher
        for (uint8_t piece[32]; bytes >= sizeof piece; bytes -= sizeof piece) {
            to -= sizeof piece;
            from -= sizeof piece;
            std::memcpy(piece, from, sizeof piece);
            std::memcpy(to, piece, sizeof piece);
        }
    for (T v; bytes; bytes -= sizeof v) {
        to -= sizeof v;
        from -= sizeof v;
        std::memcpy(&v, from, sizeof v);
        std::memcpy(to, &v, sizeof v);
    }
}
template <class T> inline void x64_fill(uint8_t* to, T v, uint64_t count) {
    if (v == T(uint64_t(uint8_t(v)) * 0x0101010101010101ull)) { std::memset(to, uint8_t(v), size_t(count * sizeof v)); return; }
    for (; count; --count, to += sizeof v) std::memcpy(to, &v, sizeof v);
}

// ---------------------------------------------------------------------------------------------------- rep, repe, repne
// A count of 0 changes nothing: no register, no flag, and with 32-bit addresses not the upper halves either (AMD's processors; Intel's clear some of them).
// `ordered` false: the function is in the configuration's `plain_memory`, and pays for no fence.
template <class T, class A> inline void x64_rep_movs(X64Context& c, uint64_t segment, bool ordered) {
    const A count = A(c.r[X64_RCX]), from = A(c.r[X64_RSI]), to = A(c.r[X64_RDI]), step = x64_string_step<T, A>(c);
    if (count == 0) return;
    const bool down = c.df != 0;
    A lowest_from, lowest_to;
    x64_string_fence(ordered);
    if (x64_string_range<T, A>(from, count, down, lowest_from) && x64_string_range<T, A>(to, count, down, lowest_to)) {
        const uint64_t bytes = uint64_t(count) * sizeof(T);
        if (down) x64_copy_down<T>(X64_MEM(lowest_to) + bytes, X64_MEM(segment + lowest_from) + bytes, bytes);
        else x64_copy_up<T>(X64_MEM(lowest_to), X64_MEM(segment + lowest_from), bytes);
    } else {
        A f = from, t = to;
        for (A left = count; left; --left, f = A(f + step), t = A(t + step)) x64_store_plain<T>(t, x64_load_plain<T>(segment + f));
    }
    x64_string_fence(ordered);
    c.r[X64_RSI] = A(from + A(count * step));
    c.r[X64_RDI] = A(to + A(count * step));
    c.r[X64_RCX] = 0;
}
template <class T, class A> inline void x64_rep_stos(X64Context& c, bool ordered) {
    const A count = A(c.r[X64_RCX]), to = A(c.r[X64_RDI]), step = x64_string_step<T, A>(c);
    if (count == 0) return;
    const T v = T(c.r[X64_RAX]);
    A lowest;
    x64_string_fence(ordered);
    if (x64_string_range<T, A>(to, count, c.df != 0, lowest)) x64_fill<T>(X64_MEM(lowest), v, count);
    else {
        A t = to;
        for (A left = count; left; --left, t = A(t + step)) x64_store_plain<T>(t, v);
    }
    x64_string_fence(ordered);
    c.r[X64_RDI] = A(to + A(count * step));
    c.r[X64_RCX] = 0;
}
template <class T, class A> inline void x64_rep_lods(X64Context& c, uint64_t segment) {                      // only the last element stays in the register
    const A count = A(c.r[X64_RCX]), from = A(c.r[X64_RSI]), step = x64_string_step<T, A>(c);
    if (count == 0) return;
    x64_set_accumulator<T>(c, X64_LOAD(T, segment + A(from + A(A(count - 1) * step))));
    c.r[X64_RSI] = A(from + A(count * step));
    c.r[X64_RCX] = 0;
}
// WhileEqual: repe, which goes on while the elements are the same; repne goes on while they differ. The flags are those of the last pair that was compared.
template <class T, class A, bool WhileEqual> inline void x64_rep_cmps(X64Context& c, uint64_t segment, uint32_t live) {
    A count = A(c.r[X64_RCX]), from = A(c.r[X64_RSI]), to = A(c.r[X64_RDI]);
    if (count == 0) return;
    const A step = x64_string_step<T, A>(c);
    T a, b;
    do {
        a = X64_LOAD(T, segment + from);
        b = X64_LOAD(T, to);
        from = A(from + step);
        to = A(to + step);
        --count;
    } while (count != 0 && (a == b) == WhileEqual);
    c.r[X64_RSI] = from;
    c.r[X64_RDI] = to;
    c.r[X64_RCX] = count;
    x64_sub<T>(c, a, b, live);
}
template <class T, class A, bool WhileEqual> inline void x64_rep_scas(X64Context& c, uint32_t live) {
    A count = A(c.r[X64_RCX]), to = A(c.r[X64_RDI]);
    if (count == 0) return;
    const A step = x64_string_step<T, A>(c);
    const T a = T(c.r[X64_RAX]);
    T b;
    do {
        b = X64_LOAD(T, to);
        to = A(to + step);
        --count;
    } while (count != 0 && (a == b) == WhileEqual);
    c.r[X64_RDI] = to;
    c.r[X64_RCX] = count;
    x64_sub<T>(c, a, b, live);
}

#endif  // NUE_LEGACY_X64_STRING_H
