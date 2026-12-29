#include "a64/analyse/effect.hpp"

namespace nue::legacy::arm::tool::a64::find {
namespace {
constexpr uint32_t bits(uint32_t w, uint32_t low, uint32_t count) { return w >> low & ((uint32_t(1) << count) - 1); }
constexpr int64_t signed_bits(uint32_t w, uint32_t low, uint32_t count) { return int64_t(uint64_t(w >> low) << (64 - count)) >> (64 - count); }
constexpr uint32_t zr(uint32_t r) { return r == 31 ? 0 : uint32_t(1) << r; }            // where 31 is the zero register
constexpr uint32_t sp(uint32_t r) { return uint32_t(1) << r; }                          // where it is sp

void memory(uint32_t w, Effect& e) {
    const uint32_t t = bits(w, 0, 5), n = bits(w, 5, 5), u = bits(w, 10, 5), m = bits(w, 16, 5), size = bits(w, 30, 2), opc = bits(w, 22, 2);
    const bool vector = bits(w, 26, 1);
    e.vector = vector;
    e.base = uint8_t(n);
    if ((w & 0x3B000000) == 0x18000000) {                                               // literals
        if (!vector && size == 3) return;                                               // prfm
        e.memory = Effect::Load;
        e.literal = true;
        e.offset = signed_bits(w, 5, 19) * 4;
        e.bytes = uint8_t(vector ? 4 << size : size == 1 ? 8 : 4);
        if (!vector) { e.first = uint8_t(t); e.writes = zr(t); e.sign = size == 2; }
        return;
    }
    e.reads = sp(n);
    if ((w & 0x3A000000) == 0x28000000) {                                               // pairs
        const uint32_t mode = bits(w, 23, 2), scale = 2 + (vector ? size : bits(w, 31, 1));
        const int64_t by = signed_bits(w, 15, 7) * (int64_t(1) << scale);
        const bool load = bits(w, 22, 1);
        e.memory = load ? Effect::Load : Effect::Store;
        e.bytes = uint8_t(1u << scale);
        e.pair = true;
        e.sign = !vector && size == 1;
        e.moves = mode & 1;
        e.behind = mode == 1;
        e.moves_by = e.moves ? by : 0;
        e.offset = mode == 1 ? 0 : by;
        if (!vector) {
            e.first = uint8_t(t);
            e.second = uint8_t(u);
            (load ? e.writes : e.reads) |= zr(t) | zr(u);
        }
        if (e.moves) e.writes |= sp(n);
        return;
    }
    if ((w & 0x3F000000) == 0x08000000) {                                               // exclusive and ordered
        const bool ordered = bits(w, 23, 1), load = bits(w, 22, 1), second = bits(w, 21, 1);
        e.bytes = uint8_t(1u << size);
        if (ordered && second) { e.memory = Effect::Atomic; e.reads |= zr(m) | zr(t); e.writes |= zr(m); }                             // cas
        else if (!ordered && second && size < 2) {                                      // casp
            e.memory = Effect::Atomic;
            e.reads |= zr(m) | zr(m + 1 & 31) | zr(t) | zr(t + 1 & 31);
            e.writes |= zr(m) | zr(m + 1 & 31);
        } else if (load) {
            e.memory = ordered ? Effect::Load : Effect::LoadExclusive;
            e.first = uint8_t(t);
            e.writes |= zr(t) | (second ? zr(u) : 0);
        } else {
            e.memory = ordered ? Effect::Store : Effect::StoreExclusive;
            e.first = uint8_t(t);
            e.reads |= zr(t) | (second ? zr(u) : 0);
            if (!ordered) e.writes |= zr(m);
        }
        return;
    }
    if ((w & 0xBE000000) == 0x0C000000) {                                               // ld1 to st4
        e.vector = true;
        e.memory = bits(w, 22, 1) ? Effect::Load : Effect::Store;
        e.indexed = true;
        if (bits(w, 23, 1)) {                                                           // by how much depends on the form: here only that it moves
            e.reads |= zr(m);
            e.writes |= sp(n);
            e.moves = e.behind = true;
            e.moves_by = 1;
        }
        return;
    }
    const uint32_t form = w & 0x3B200C00;
    if (form == 0x38200000) {                                                           // ldadd to swp, ldapr
        const bool only_loads = bits(w, 12, 4) == 12;
        e.memory = only_loads ? Effect::Load : Effect::Atomic;
        e.bytes = uint8_t(1u << size);
        if (only_loads) e.first = uint8_t(t);
        else e.reads |= zr(m);
        e.writes |= zr(t);
        return;
    }
    const uint32_t scale = vector ? size | (opc >> 1) << 2 : size;
    e.bytes = uint8_t(1u << (scale & 7));
    if ((w & 0x3B000000) == 0x39000000) e.offset = int64_t(bits(w, 10, 12)) << scale;
    else if (form == 0x38200800) { e.indexed = true; e.reads |= zr(m); }
    else if (form == 0x38000000 || form == 0x38000400 || form == 0x38000800 || form == 0x38000C00) {
        const uint32_t mode = bits(w, 10, 2);
        const int64_t by = signed_bits(w, 12, 9);
        e.moves = mode & 1;
        e.behind = mode == 1;
        e.offset = mode == 1 ? 0 : by;
        e.moves_by = e.moves ? by : 0;
        if (e.moves) e.writes |= sp(n);
    } else { e.memory = Effect::System; return; }                                       // nothing that this processor has
    if (vector) e.memory = opc & 1 ? Effect::Load : Effect::Store;
    else if (size == 3 && opc == 2) { e.reads = 0; }                                    // prfm
    else {
        e.memory = opc ? Effect::Load : Effect::Store;
        e.first = uint8_t(t);
        e.sign = opc > 1;
        (opc ? e.writes : e.reads) |= zr(t);
    }
}
}  // namespace

Effect effect(uint32_t w) {
    Effect e;
    const uint32_t d = bits(w, 0, 5), n = bits(w, 5, 5), m = bits(w, 16, 5), group = bits(w, 25, 4);
    if ((group & 14) == 8) {                                                            // immediates
        const uint32_t what = bits(w, 29, 2);
        switch (bits(w, 23, 3)) {
            case 0: case 1: e.writes = zr(d); break;
            case 2: e.reads = sp(n); e.writes_flags = what & 1; e.writes = what & 1 ? zr(d) : sp(d); break;
            case 4: e.reads = zr(n); e.writes_flags = what == 3; e.writes = what == 3 ? zr(d) : sp(d); break;
            case 5: e.reads = what == 3 ? zr(d) : 0; e.writes = zr(d); break;
            case 6: e.reads = zr(n) | (what == 1 ? zr(d) : 0); e.writes = zr(d); break;
            case 7: e.reads = zr(n) | zr(m); e.writes = zr(d); break;
            default: e.reads = sp(n); e.writes = sp(d); break;
        }
    } else if ((group & 5) == 4) memory(w, e);
    else if ((group & 7) == 5) {                                                        // registers
        const bool flags = bits(w, 29, 1);
        e.reads = zr(n) | zr(m);
        e.writes = zr(d);
        if ((w & 0x1F000000) == 0x0A000000) e.writes_flags = bits(w, 29, 2) == 3;
        else if ((w & 0x1F200000) == 0x0B200000) { e.reads = sp(n) | zr(m); e.writes_flags = flags; e.writes = flags ? zr(d) : sp(d); }
        else if ((w & 0x1F000000) == 0x0B000000) e.writes_flags = flags;
        else if ((w & 0x1F000000) == 0x1B000000) e.reads |= zr(bits(w, 10, 5));
        else if ((w & 0x1FE00000) == 0x1A000000) { e.reads_flags = true; e.writes_flags = flags; }
        else if ((w & 0x1FE00000) == 0x1A400000) { e.reads_flags = e.writes_flags = true; e.writes = 0; if (bits(w, 11, 1)) e.reads = zr(n); }
        else if ((w & 0x1FE00000) == 0x1A800000) e.reads_flags = true;
        else if ((w & 0x5FE00000) == 0x5AC00000) e.reads = zr(n);                       // one source
    } else if ((group & 7) == 7) {                                                      // floating point, vectors
        e.vector = true;
        if ((w & 0x5F203C00) == 0x1E202000) e.writes_flags = true;                      // fcmp
        else if ((w & 0x5F200C00) == 0x1E200400) e.reads_flags = e.writes_flags = true; // fccmp
        else if ((w & 0x5F200C00) == 0x1E200C00) e.reads_flags = true;                  // fcsel
        else if ((w & 0x5F200000) == 0x1E000000 || (w & 0x5F20FC00) == 0x1E200000) {    // between a general register and a vector one
            const uint32_t what = bits(w, 16, 3);
            if (what == 2 || what == 3 || what == 7) e.reads = zr(n);
            else e.writes = zr(d);
        } else if ((w & 0x9FE08400) == 0x0E000400) {
            const uint32_t what = bits(w, 11, 4);
            if (what == 5 || what == 7) e.writes = zr(d);                               // smov, umov
            else if (what == 1 || what == 3) e.reads = zr(n);                           // dup, ins
        }
    } else if ((w & 0xFC000000) == 0x94000000 || (w & 0xFFFFFC1F) == 0xD63F0000) {      // bl, blr
        e.memory = Effect::System;
        e.reads = 0xFFFFFFFF;
        e.writes = 0x4007FFFF;
        e.writes_flags = true;
    } else if ((w & 0xFFFFF01F) == 0xD503201F || (w & 0xFFFFF01F) == 0xD503301F) e.waits = true;
    else if ((w & 0xFFF00000) == 0xD5300000) e.writes = zr(d);                          // mrs
    else if ((w & 0xFFF00000) == 0xD5100000) { e.reads = zr(d); e.writes_flags = true; e.memory = Effect::System; }
    else if ((w & 0x7E000000) == 0x34000000 || (w & 0x7E000000) == 0x36000000) e.reads = zr(d);
    else if ((w & 0xFF000010) == 0x54000000) e.reads_flags = true;
    else if ((w & 0xFC000000) == 0x14000000) {}
    else if ((w & 0xFF9FFC1F) == 0xD61F0000) e.reads = zr(n);                           // br, ret
    else { e.memory = Effect::System; e.reads = 0xFFFFFFFF; e.writes = 0x0003FFFF; e.writes_flags = true; }     // svc, dc, ic, and what nobody knows
    return e;
}

}  // namespace nue::legacy::arm::tool::a64::find
