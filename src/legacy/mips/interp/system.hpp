// What leaves the guest: system calls, break, traps, coprocessor 0. The bridge answers all of it (host.hpp), and hears the same as from translated code (emit/system.cpp).
#pragma once

#include "frame.hpp"

namespace nue::legacy::mips::interp {

template <class Context> inline bool trap(Frame<Context>& f, bool when) {
    if (when) f.ask([&] { f.ctx.host->trap(f.ctx, f.base, f.pc); });
    return true;
}

// Compares two registers, or a register and a number. MIPS II and later.
template <class Context> inline bool traps(Frame<Context>& f) {
    const uint64_t a = f.a, b = f.word.op() == 0x00 ? f.b : uint64_t(int64_t(f.word.simm()));
    if (f.word.op() == 0x00) {
        switch (f.word.function()) {
        case 0x30: return trap(f, int64_t(a) >= int64_t(b));
        case 0x31: return trap(f, a >= b);
        case 0x32: return trap(f, int64_t(a) < int64_t(b));
        case 0x33: return trap(f, a < b);
        case 0x34: return trap(f, a == b);
        case 0x36: return trap(f, a != b);
        default: return false;
        }
    }
    switch (f.word.rt()) {
    case 0x08: return trap(f, int64_t(a) >= int64_t(b));
    case 0x09: return trap(f, a >= b);
    case 0x0A: return trap(f, int64_t(a) < int64_t(b));
    case 0x0B: return trap(f, a < b);
    case 0x0C: return trap(f, a == b);
    case 0x0E: return trap(f, a != b);
    default: return false;
    }
}

template <class Context> inline bool coprocessor0(Frame<Context>& f) {
    const Word w = f.word;
    Context& ctx = f.ctx;
    // The R5900 has several registers behind one number, for breakpoints and for counting (24 and 25), and says which in the low bits. Host::cop0_read has no place for that, and the recompiler refuses these words
    if constexpr (std::is_same_v<Context, R5900Context>) if (w.rs() < 0x08 && (w.bits & 0x7FF) != 0) return false;
    switch (w.rs()) {
    case 0x00: f.loaded32(w.rt(), uint32_t(ctx.host->cop0_read(ctx, w.rd()))); return true;                                                          // mfc0
    case 0x04: ctx.host->cop0_write(ctx, w.rd(), wide<Context> ? uint64_t(int64_t(int32_t(uint32_t(f.b)))) : uint64_t(uint32_t(f.b))); return true;    // mtc0
    case 0x01: if (!wide<Context>) return false; f.write64(w.rt(), ctx.host->cop0_read(ctx, w.rd())); return true;                                     // dmfc0, dmtc0
    case 0x05: if (!wide<Context>) return false; ctx.host->cop0_write(ctx, w.rd(), f.b); return true;
    case 0x10: break;
    default: return false;
    }
    bool known = false;
    switch (w.function()) {
    case 0x10: known = true; break;                                                                                                                 // rfe
    case 0x01: case 0x02: case 0x06: case 0x08: case 0x18: known = !mips1<Context>; break;                                                          // tlbr, tlbwi, tlbwr, tlbp, eret
    case 0x38: case 0x39: known = std::is_same_v<Context, R5900Context>; break;                                                                     // ei, di
    default: break;
    }
    if (known) f.ask([&] { ctx.host->cop0(ctx, f.base, f.pc, w.bits); });
    return known;
}

template <class Context> inline bool system(Frame<Context>& f) {
    const Word w = f.word;
    switch (w.op()) {
    case 0x00:
        if (w.function() == 0x0C) { f.ask([&] { f.ctx.host->syscall(f.ctx, f.base, f.pc, w.code()); }); return true; }
        if (w.function() == 0x0D) { f.ask([&] { f.ctx.host->breakpoint(f.ctx, f.base, f.pc, w.code()); }); return true; }
        [[fallthrough]];
    case 0x01:
        if constexpr (!mips1<Context>) return traps(f);
        else return false;
    case 0x10: return coprocessor0(f);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
