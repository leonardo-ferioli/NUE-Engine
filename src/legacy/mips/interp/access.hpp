// Loads and stores of the general registers. Every address may be a device's or memory's: the interpreter always asks (load, store of memory.hpp), where the recompiler sometimes knows.
#pragma once

#include "frame.hpp"
#include "nue_legacy/mips/ops/unaligned.hpp"

namespace nue::legacy::mips::interp {

template <class Memory, class T, class Context> inline T read(Frame<Context>& f, uint32_t address) { return load<Memory, T>(f.ctx, f.base, address); }
template <class Memory, class T, class Context> inline void write(Frame<Context>& f, uint32_t address, T v) { store<Memory, T>(f.ctx, f.base, address, v); }

enum class Half : uint8_t { left, right };

// lwl, lwr, ldl, ldr: the aligned word whole, and the bytes on one side of the address go into the register. On the R3000A it is merged with the value on its way there, which f.b is (run.hpp).
template <class Memory, class T, class Context> inline bool load_part(Frame<Context>& f, Half half) {
    const uint32_t at = f.address();
    const T word = read<Memory, T>(f, at & ~uint32_t(sizeof(T) - 1));
    const unsigned rt = f.word.rt();
    if (!rt) return true;
    typename Context::Gpr merged = f.ctx.r[rt];
    if constexpr (mips1<Context>) set32(merged, uint32_t(f.b));
    if constexpr (sizeof(T) == 8) half == Half::left ? ops::unaligned::ldl<Memory::big_endian>(merged, word, at) : ops::unaligned::ldr<Memory::big_endian>(merged, word, at);
    else half == Half::left ? ops::unaligned::lwl<Memory::big_endian>(merged, word, at) : ops::unaligned::lwr<Memory::big_endian>(merged, word, at);
    if constexpr (mips1<Context>) f.loaded32(rt, lo32(merged));
    else f.ctx.r[rt] = merged;
    return true;
}
// swl, swr, sdl, sdr: only the bytes on one side of the address are written, in aligned pieces
template <class Memory, class T, class Context> inline bool store_part(Frame<Context>& f, Half half) {
    const uint32_t at = f.address();
    const auto put = [&](uint32_t to, auto part) { write<Memory, decltype(part)>(f, to, part); };
    if constexpr (sizeof(T) == 8) half == Half::left ? ops::unaligned::sdl<Memory::big_endian>(f.b, at, put) : ops::unaligned::sdr<Memory::big_endian>(f.b, at, put);
    else half == Half::left ? ops::unaligned::swl<Memory::big_endian>(uint32_t(f.b), at, put) : ops::unaligned::swr<Memory::big_endian>(uint32_t(f.b), at, put);
    return true;
}

// ll, lld, sc, scd. Who comes between the two is the system's to say: it clears ll_bit (emit/memory.cpp).
template <class Memory, class T, class Context> inline bool load_linked(Frame<Context>& f) {
    f.ctx.ll_bit = 1;
    const T v = read<Memory, T>(f, f.address());
    if constexpr (sizeof(T) == 8) f.write64(f.word.rt(), v);
    else f.write32(f.word.rt(), v);
    return true;
}
template <class Memory, class T, class Context> inline bool store_conditional(Frame<Context>& f) {
    const bool linked = f.ctx.ll_bit != 0;
    if (linked) write<Memory, T>(f, f.address(), T(f.b));
    f.write32(f.word.rt(), linked ? 1 : 0);
    return true;
}

template <class Memory, class Context> inline bool access(Frame<Context>& f) {
    constexpr bool linked = std::is_same_v<Context, Vr4300Context> || std::is_same_v<Context, AllegrexContext>;
    const Word w = f.word;
    const unsigned rt = w.rt();
    switch (w.op()) {
    case 0x00:
        if constexpr (!mips1<Context>) if (w.function() == 0x0F) return true;                // sync: this thread's accesses are in order anyway
        return false;
    case 0x20: f.loaded32(rt, uint32_t(int32_t(int8_t(read<Memory, uint8_t>(f, f.address()))))); return true;
    case 0x21: f.loaded32(rt, uint32_t(int32_t(int16_t(read<Memory, uint16_t>(f, f.address()))))); return true;
    case 0x22: return load_part<Memory, uint32_t>(f, Half::left);
    case 0x23: f.loaded32(rt, read<Memory, uint32_t>(f, f.address())); return true;
    case 0x24: f.loaded32(rt, read<Memory, uint8_t>(f, f.address())); return true;
    case 0x25: f.loaded32(rt, read<Memory, uint16_t>(f, f.address())); return true;
    case 0x26: return load_part<Memory, uint32_t>(f, Half::right);
    case 0x28: write<Memory, uint8_t>(f, f.address(), uint8_t(f.b)); return true;
    case 0x29: write<Memory, uint16_t>(f, f.address(), uint16_t(f.b)); return true;
    case 0x2A: return store_part<Memory, uint32_t>(f, Half::left);
    case 0x2B: write<Memory, uint32_t>(f, f.address(), uint32_t(f.b)); return true;
    case 0x2E: return store_part<Memory, uint32_t>(f, Half::right);
    default: break;
    }
    if constexpr (!mips1<Context>) {
        switch (w.op()) {
        case 0x2F: case 0x33: return true;                                                   // cache, pref: there are no caches to keep
        case 0x30: if constexpr (linked) return load_linked<Memory, uint32_t>(f); else return false;
        case 0x38: if constexpr (linked) return store_conditional<Memory, uint32_t>(f); else return false;
        default: break;
        }
    }
    if constexpr (wide<Context>) {
        switch (w.op()) {
        case 0x1A: return load_part<Memory, uint64_t>(f, Half::left);
        case 0x1B: return load_part<Memory, uint64_t>(f, Half::right);
        case 0x27: f.write64(rt, read<Memory, uint32_t>(f, f.address())); return true;
        case 0x2C: return store_part<Memory, uint64_t>(f, Half::left);
        case 0x2D: return store_part<Memory, uint64_t>(f, Half::right);
        case 0x37: f.write64(rt, read<Memory, uint64_t>(f, f.address())); return true;
        case 0x3F: write<Memory, uint64_t>(f, f.address(), f.b); return true;
        case 0x34: if constexpr (linked) return load_linked<Memory, uint64_t>(f); else return false;
        case 0x3C: if constexpr (linked) return store_conditional<Memory, uint64_t>(f); else return false;
        default: break;
        }
    }
    return false;
}

}  // namespace nue::legacy::mips::interp
