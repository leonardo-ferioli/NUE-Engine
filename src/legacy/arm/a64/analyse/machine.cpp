// What each instruction does to a State. The groups follow the manual's chapter on encodings (C4.1). What is not named here is forgotten: a register that it writes becomes
// unknown, and an instruction that nobody knows makes everything unknown.
//
// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt). Added:
// values that pairs load, sttr and ldtr, system calls.
#include "a64/analyse/state.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {
namespace {

constexpr uint32_t bits(uint32_t w, uint32_t low, uint32_t count) { return w >> low & ((uint32_t(1) << count) - 1); }
constexpr uint64_t signed_bits(uint32_t w, uint32_t low, uint32_t count) { return extended(bits(w, low, count), count); }
constexpr Op kShifts[] = {Op::Lsl, Op::Lsr, Op::Asr, Op::Ror};

std::pair<Value, uint64_t> split(Pool& pool, Value address) {
    if (address->op == Op::Add && address->y->constant()) return {address->x, address->y->value};
    if (address->constant()) return {pool.constant(0), address->value};
    return {address, 0};
}

}  // namespace

State::State(Pool& pool) : pool_(pool) { for (uint32_t r = 0; r < 32; ++r) regs[r] = pool.entry(r); }

void State::lose_all() {
    for (Value& r : regs) r = pool_.unknown();
    flags_ = nullptr;
    lose_memory();
}
void State::call() {
    for (uint32_t r = 0; r < 19; ++r) regs[r] = pool_.unknown();
    regs[30] = pool_.unknown();
    flags_ = nullptr;
    lose_memory();
}

// What may overlap is forgotten: the same base with offsets that meet, or another base.
void State::store(Value address, uint32_t bytes, Value v) {
    const auto [base, offset] = split(pool_, address);
    ++epoch_;
    std::erase_if(stored_, [&, base = base, offset = offset](const Stored& s) {
        if (s.base != base) return true;
        const int64_t apart = int64_t(offset - s.offset);
        return apart < int64_t(s.bytes) && -apart < int64_t(bytes);
    });
    stored_.push_back({base, offset, bytes, v});
}
Value State::load(uint32_t bytes, bool sign, uint32_t size, Value address) {
    const auto [base, offset] = split(pool_, address);
    for (const Stored& s : stored_) {
        if (s.base != base || s.offset != offset || s.bytes != bytes) continue;
        if (bytes == 8) return s.value;
        if (bytes == 4) return size == 32 ? s.value : sign ? pool_.sign(s.value) : pool_.zero(s.value);
        return sign ? pool_.narrow(bytes * 8, true, size, s.value) : pool_.binary(Op::And, 32, s.value, pool_.constant(ones(bytes * 8)));
    }
    return pool_.load(bytes, sign, size, address, epoch_);
}

void State::immediate(uint32_t w, uint32_t offset) {
    const uint32_t d = bits(w, 0, 5), n = bits(w, 5, 5), size = w >> 31 ? 64 : 32;
    switch (bits(w, 23, 3)) {
        case 0: case 1: {                                                                   // adr, adrp
            const uint64_t by = extended(bits(w, 5, 19) << 2 | bits(w, 29, 2), 21), at = kImage + offset;
            set(d, 64, pool_.constant(w >> 31 ? (at & ~uint64_t(0xFFF)) + (by << 12) : at + by));
            return;
        }
        case 2: {                                                                           // add, sub
            const bool minus = bits(w, 30, 1), flags = bits(w, 29, 1);
            const Value x = get(n, size, true), y = pool_.constant(uint64_t(bits(w, 10, 12)) << (bits(w, 22, 1) ? 12 : 0), size);
            if (flags) flags_ = pool_.flags(minus ? Op::SetSub : Op::SetAdd, size, x, y);
            set(d, size, pool_.binary(minus ? Op::Sub : Op::Add, size, x, y), !flags);
            return;
        }
        case 4: {                                                                           // and, orr, eor, ands
            uint64_t v = 0;
            if (!logical_immediate(w, v)) return lose_all();
            const uint32_t what = bits(w, 29, 2);
            const Value r = pool_.binary(what == 1 ? Op::Orr : what == 2 ? Op::Eor : Op::And, size, get(n, size), pool_.constant(v, size));
            if (what == 3) flags_ = pool_.flags(Op::SetLogic, size, r, nullptr);
            set(d, size, r, what != 3);
            return;
        }
        case 5: {                                                                           // movn, movz, movk
            const uint32_t what = bits(w, 29, 2), at = bits(w, 21, 2) * 16;
            const uint64_t v = uint64_t(bits(w, 5, 16)) << at;
            if (what == 0) set(d, size, pool_.constant(~v, size));
            else if (what == 2) set(d, size, pool_.constant(v, size));
            else if (what == 3) {
                const Value old = get(d, size);
                set(d, size, old->constant() ? pool_.constant((old->value & ~(uint64_t(0xFFFF) << at)) | v, size) : pool_.unknown());
            } else lose_all();
            return;
        }
        case 6: {                                                                           // sbfm, bfm, ubfm
            const uint32_t what = bits(w, 29, 2), immr = bits(w, 16, 6), imms = bits(w, 10, 6);
            if (what == 3 || immr >= size || imms >= size) return lose(d, size);
            if (what == 1) set(d, size, pool_.inserted(size, immr, imms, get(d, size), get(n, size)));
            else set(d, size, pool_.bits(size, what == 0, immr, imms, get(n, size)));
            return;
        }
        case 7:                                                                             // extr, and ror when both registers are the same
            if (bits(w, 16, 5) == n) set(d, size, pool_.shift(Op::Ror, size, get(n, size), bits(w, 10, 6)));
            else lose(d, size);
            return;
        default: lose(d, 64, true);                                                         // addg, subg: a tagged address
    }
}

void State::registers(uint32_t w) {
    const uint32_t d = bits(w, 0, 5), n = bits(w, 5, 5), m = bits(w, 16, 5), size = w >> 31 ? 64 : 32;
    if ((w & 0x1F000000) == 0x0A000000) {                                                   // and, bic, orr, orn, eor, eon, ands, bics
        static constexpr Op kPlain[] = {Op::And, Op::Orr, Op::Eor, Op::And}, kInverted[] = {Op::Bic, Op::Orn, Op::Eon, Op::Bic};
        const uint32_t what = bits(w, 29, 2);
        const Value y = pool_.shift(kShifts[bits(w, 22, 2)], size, get(m, size), bits(w, 10, 6));
        const Value r = pool_.binary((bits(w, 21, 1) ? kInverted : kPlain)[what], size, get(n, size), y);
        if (what == 3) flags_ = pool_.flags(Op::SetLogic, size, r, nullptr);
        set(d, size, r);
    } else if ((w & 0x1F000000) == 0x0B000000) {                                            // add, sub: shifted, extended
        const bool minus = bits(w, 30, 1), flags = bits(w, 29, 1), wide_form = bits(w, 21, 1);
        if (!wide_form && bits(w, 22, 2) == 3) return lose_all();
        const Value x = get(n, size, wide_form);
        const Value y = wide_form ? pool_.shift(Op::Lsl, size, pool_.extend(get(m, 64), bits(w, 13, 3), size), bits(w, 10, 3))
                                  : pool_.shift(kShifts[bits(w, 22, 2)], size, get(m, size), bits(w, 10, 6));
        if (flags) flags_ = pool_.flags(minus ? Op::SetSub : Op::SetAdd, size, x, y);
        set(d, size, pool_.binary(minus ? Op::Sub : Op::Add, size, x, y), wide_form && !flags);
    } else if ((w & 0x1FE00000) == 0x1A400000 && bits(w, 29, 1)) {                          // ccmp, ccmn
        const Value y = bits(w, 11, 1) ? pool_.constant(m) : get(m, size);
        flags_ = pool_.flags_if(size, get(n, size), y, !bits(w, 30, 1), bits(w, 12, 4), bits(w, 0, 4), flags_);
    } else if ((w & 0x1FE00000) == 0x1A000000 && (w & 0xFC00)) {                            // rmif, setf
        flags_ = nullptr;
    } else if ((w & 0x1FE00800) == 0x1A800000 && !bits(w, 29, 1)) {                         // csel, csinc, csinv, csneg
        const Value x = get(n, size);
        Value y = get(m, size);
        if (bits(w, 10, 1)) y = bits(w, 30, 1) ? pool_.binary(Op::Sub, size, pool_.constant(0), y) : pool_.binary(Op::Add, size, y, pool_.constant(1));
        else if (bits(w, 30, 1)) y = pool_.binary(Op::Eor, size, y, pool_.constant(ones(size)));
        // What decides belongs to the value: two `cset w0, ne` behind different comparisons are not the same.
        set(d, size, pool_.select(size, x, y, bits(w, 12, 4), flags_ ? flags_ : pool_.unknown()));
    } else {                                                                                // adc, sbc, mul, div, shifts by a register, clz ...
        lose(d, size);
        if ((w & 0x1FE00000) == 0x1A000000 && bits(w, 29, 1)) flags_ = nullptr;
    }
}

void State::memory(uint32_t w, uint32_t offset) {
    const uint32_t t = bits(w, 0, 5), n = bits(w, 5, 5), size = bits(w, 30, 2), opc = bits(w, 22, 2);
    const bool vector = bits(w, 26, 1);
    if ((w & 0x3B000000) == 0x18000000) {                                                   // ldr, ldrsw from a literal; prfm
        if (vector || size == 3) return;
        const Value at = pool_.constant(kImage + offset + (signed_bits(w, 5, 19) << 2));
        set(t, 64, size == 1 ? load(8, false, 64, at) : size == 2 ? load(4, true, 64, at) : pool_.zero(load(4, false, 32, at)));
        return;
    }
    if ((w & 0x3A000000) == 0x28000000) {                                                   // pairs
        const uint32_t mode = bits(w, 23, 2), scale = 2 + (vector ? size : bits(w, 31, 1)), u = bits(w, 10, 5);
        const bool loads = bits(w, 22, 1);
        const Value base = get(n, 64, true), moved = pool_.binary(Op::Add, 64, base, pool_.constant(signed_bits(w, 15, 7) << scale)), at = mode == 1 ? base : moved;
        const uint32_t bytes = 1u << scale;
        if (vector) { if (!loads) lose_memory(); }
        else if (loads) {
            const bool sign = size == 1;                                                    // ldpsw
            const uint32_t wide = bytes == 8 || sign ? 64 : 32;
            const Value first = load(bytes, sign, wide, at), second = load(bytes, sign, wide, pool_.binary(Op::Add, 64, at, pool_.constant(bytes)));
            set(t, wide, first);
            set(u, wide, second);
        } else {
            const Value first = get(t, bytes * 8), second = get(u, bytes * 8);
            store(at, bytes, first);
            store(pool_.binary(Op::Add, 64, at, pool_.constant(bytes)), bytes, second);
        }
        if (mode == 1 || mode == 3) set(n, 64, moved, true);
        return;
    }
    const uint32_t form = w & 0x3B200C00;
    if ((w & 0x3B000000) == 0x39000000 || form == 0x38000000 || form == 0x38000400 || form == 0x38000800 || form == 0x38000C00 || form == 0x38200800) {
        const uint32_t scale = vector ? size | (opc >> 1) << 2 : size;
        const Value base = get(n, 64, true);
        Value at = base, moved = nullptr;
        if (bits(w, 24, 1)) at = pool_.binary(Op::Add, 64, base, pool_.constant(uint64_t(bits(w, 10, 12)) << scale));
        else if (bits(w, 21, 1)) at = pool_.binary(Op::Add, 64, base, pool_.shift(Op::Lsl, 64, pool_.extend(get(bits(w, 16, 5), 64), bits(w, 13, 3), 64), bits(w, 12, 1) ? scale : 0));
        else {
            const Value to = pool_.binary(Op::Add, 64, base, pool_.constant(signed_bits(w, 12, 9)));
            const uint32_t mode = bits(w, 10, 2);
            if (mode & 1) moved = to;
            if (mode != 1) at = to;                                                         // 1 moves behind the access
        }
        const uint32_t bytes = 1u << size;
        if (vector) { if (!(opc & 1)) lose_memory(); }
        else if (opc == 0) store(at, bytes, get(t, size == 3 ? 64 : 32));
        else if (opc == 1) set(t, 64, size == 3 ? load(8, false, 64, at) : pool_.zero(load(bytes, false, 32, at)));
        else if (size == 3) {}                                                              // prfm
        else if (opc == 2) set(t, 64, load(bytes, true, 64, at));
        else if (size < 2) set(t, 32, load(bytes, true, 32, at));
        else return lose_all();
        if (moved) set(n, 64, moved, true);
        return;
    }
    if ((w & 0xBE000000) == 0x0C000000) {                                                   // ld1 to st4
        if (!bits(w, 22, 1)) lose_memory();
        if (bits(w, 23, 1)) lose(n, 64, true);
        return;
    }
    const uint32_t wide = size == 3 ? 64 : 32;
    if ((w & 0x3F000000) == 0x08000000) {                                                   // exclusive and ordered accesses, cas, casp
        lose(t, 64);
        lose(bits(w, 16, 5), 64);
        lose(bits(w, 10, 5), 64);
        lose_memory();
        return;
    }
    if (form == 0x38200000) {                                                               // ldadd to swp, ldapr
        lose(t, wide);
        lose_memory();
        return;
    }
    lose_all();
}

void State::vector(uint32_t w) {
    if ((w & 0x5F203C00) == 0x1E202000 || (w & 0x5F200C00) == 0x1E200400) flags_ = nullptr;                     // fcmp, fccmp
    else if ((w & 0x5F200000) == 0x1E000000 || (w & 0x5F20FC00) == 0x1E200000) {                               // to a general register: fcvt.., fmov
        const uint32_t what = bits(w, 16, 3);
        if (what != 2 && what != 3 && what != 7) lose(bits(w, 0, 5), w >> 31 ? 64 : 32);
    } else if ((w & 0x9FE08400) == 0x0E000400 && (bits(w, 11, 4) == 5 || bits(w, 11, 4) == 7)) lose(bits(w, 0, 5), bits(w, 30, 1) ? 64 : 32);      // smov, umov
}

void State::step(uint32_t w, uint32_t offset) {
    const uint32_t group = bits(w, 25, 4);
    if ((group & 14) == 8) immediate(w, offset);
    else if ((group & 5) == 4) memory(w, offset);
    else if ((group & 7) == 5) registers(w);
    else if ((group & 7) == 7) vector(w);
    else if ((w & 0xFC000000) == 0x94000000 || (w & 0xFFFFFC1F) == 0xD63F0000) call();
    else if ((w & 0xFFFFF01F) == 0xD503201F || (w & 0xFFFFF01F) == 0xD503301F) {}           // hints, barriers
    else if ((w & 0xFFF00000) == 0xD5300000) lose(bits(w, 0, 5));                           // mrs
    else if ((w & 0xFFF00000) == 0xD5100000) flags_ = nullptr;                              // msr: may be nzcv
    else if ((w & 0xFFF80000) == 0xD5080000) lose_memory();                                 // dc, ic
    else if ((w & 0xFFE0001F) == 0xD4000001) call();                                        // svc: the kernel answers in x0 and those after it
    else lose_all();
}

void State::edge(uint32_t w, bool taken) {
    if ((w & 0xFF000010) == 0x54000000) {
        if (bits(w, 0, 4) < 14 && flags_) conditions.push_back({Condition::Flags, flags_, bits(w, 0, 4), taken});
    } else if ((w & 0x7E000000) == 0x34000000) {
        const uint32_t size = w >> 31 ? 64 : 32;
        conditions.push_back({Condition::Zero, get(bits(w, 0, 5), size), size, taken != bool(bits(w, 24, 1))});
    } else if ((w & 0x7E000000) == 0x36000000) {
        conditions.push_back({Condition::Bit, get(bits(w, 0, 5), 64), (w >> 31) << 5 | bits(w, 19, 5), taken == bool(bits(w, 24, 1))});
    }
}

}  // namespace nue::legacy::arm::tool::a64::find
