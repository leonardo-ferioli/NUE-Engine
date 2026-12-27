// What one instruction that is no jump does to the state. Only what a program computes FPSCR with is followed: moves, sums, logic and shifts of numbers, words on the function's own stack. After anything else the register
// it writes is unknown.
#include "analyse/modes_follow.hpp"

#include "nue_legacy/sh/ops/integer.hpp"

#include <cstring>

namespace nue::legacy::sh::recomp::modes {

// What a store of a floating point register writes. Where SZ is not known it counts as one register: if it is a pair, then the program has left room for the second one, and what it keeps on its stack is somewhere else.
static unsigned bytes_of(Bit sz) { return sz.of == Bit::kNumber && sz.set ? 8 : 4; }

static bool has(const Instruction& i, char field) { return std::strchr(isa::row(i.op).pattern, field) != nullptr; }

void Follower::put(State& s, const Word& address, const Word& value) {
    escape(value);
    s.store(address, value);
}

// Loads and stores. False: not one of them.
bool Follower::step_memory(State& s, const Instruction& i) {
    Word& n = s.r[i.n & 15];
    Word& m = s.r[i.m & 15];
    Word& r0 = s.r[0];
    const auto down = [](const Word& w, uint32_t bytes) { return add(w, number(0u - bytes)); };
    const auto up = [](const Word& w, uint32_t bytes) { return add(w, number(bytes)); };
    switch (i.op) {
        case Op::mov_l_load: n = s.load(m); return true;
        case Op::mov_l_load_disp: n = s.load(up(m, i.displacement())); return true;
        case Op::mov_l_load_r0: n = s.load(add(r0, m)); return true;
        case Op::mov_l_load_inc: { const Word v = s.load(m); m = up(m, 4); n = v; return true; }             // the loaded value stays when n = m
        case Op::mov_b_load_inc: m = up(m, 1); n = {}; return true;
        case Op::mov_w_load_inc: m = up(m, 2); n = {}; return true;

        case Op::mov_l_store: put(s, n, m); return true;
        case Op::mov_l_store_disp: put(s, up(n, i.displacement()), m); return true;
        case Op::mov_l_store_r0: put(s, add(r0, n), m); return true;
        case Op::mov_l_store_dec: { const Word to = down(n, 4); put(s, to, m); n = to; return true; }        // the old Rm when n = m: put comes first
        case Op::mov_l_store_gbr: escape(r0); return true;
        case Op::movca_l: put(s, n, r0); return true;
        case Op::mov_b_store: s.forget(n, 1); return true;
        case Op::mov_w_store: s.forget(n, 2); return true;
        case Op::mov_b_store_disp: s.forget(up(n, i.displacement()), 1); return true;
        case Op::mov_w_store_disp: s.forget(up(n, i.displacement()), 2); return true;
        case Op::mov_b_store_r0: s.forget(add(r0, n), 1); return true;
        case Op::mov_w_store_r0: s.forget(add(r0, n), 2); return true;
        case Op::mov_b_store_dec: n = down(n, 1); s.forget(n, 1); return true;
        case Op::mov_w_store_dec: n = down(n, 2); s.forget(n, 2); return true;
        case Op::tas_b: s.forget(n, 1); return true;
        case Op::mac_l: n = up(n, 4); m = up(m, 4); return true;
        case Op::mac_w: n = up(n, 2); m = up(m, 2); return true;

        case Op::fmov_store: s.forget(n, bytes_of(s.sz())); return true;
        case Op::fmov_store_r0: s.forget(add(r0, n), bytes_of(s.sz())); return true;
        case Op::fmov_load_inc: m = further(m, s.sz(), 1); return true;
        case Op::fmov_store_dec: n = further(n, s.sz(), -1); s.forget(n, bytes_of(s.sz())); return true;
        default: return false;
    }
}

// FPSCR, and the two registers beside it that it goes through or that say who is returned to. False: none of them.
bool Follower::step_fpscr(State& s, const Instruction& i) {
    Word& n = s.r[i.n & 15];
    Word& m = s.r[i.m & 15];
    Word& fpscr = s.r[kFpscr];
    const auto write = [&](const Word& v) { fpscr = v.kind == Word::number ? number(v.value & kFpscrBits) : v; };
    const auto pop = [&] { const Word v = s.load(m); m = add(m, number(4)); return v; };
    const auto push = [&](const Word& v) { const Word to = add(n, number(0u - 4u)); put(s, to, v); n = to; };
    switch (i.op) {
        case Op::fschg: fpscr = xor_words(fpscr, number(kFpscrSz)); return true;
        case Op::frchg: fpscr = xor_words(fpscr, number(kFpscrFr)); return true;
        case Op::lds_fpscr: write(m); return true;
        case Op::lds_l_fpscr: write(pop()); return true;
        case Op::sts_fpscr: n = fpscr; return true;
        case Op::sts_l_fpscr: push(fpscr); return true;
        case Op::lds_fpul: escape(m); s.r[kFpul] = m; return true;
        case Op::lds_l_fpul: s.r[kFpul] = pop(); return true;
        case Op::sts_fpul: n = s.r[kFpul]; return true;
        case Op::sts_l_fpul: push(s.r[kFpul]); return true;
        case Op::flds: case Op::ftrc: case Op::fcnvds: s.r[kFpul] = {}; return true;
        case Op::lds_pr: escape(m); s.r[kPr] = m; return true;
        case Op::lds_l_pr: s.r[kPr] = pop(); return true;
        case Op::sts_pr: n = s.r[kPr]; return true;
        case Op::sts_l_pr: push(s.r[kPr]); return true;
        default: return false;
    }
}

void Follower::step(State& s, const Instruction& i) {
    if (step_memory(s, i) || step_fpscr(s, i)) return;
    Word& n = s.r[i.n & 15];
    Word& m = s.r[i.m & 15];
    Word& r0 = s.r[0];
    // A result that nobody follows takes the numbers it was made from with it.
    const auto result = [&](Word& to, const Word& v, const Word& a, const Word& b) {
        if (v.kind != Word::number) { escape(a); escape(b); }
        to = v;
    };
    const auto shifted = [&](uint32_t v) { n = n.kind == Word::number ? number(v) : Word{}; };
    const Word small = of_bits({Bit::kNumber, false}, {Bit::kNumber, false});
    uint32_t v = 0;
    switch (i.op) {
        case Op::mov_reg: n = m; return;
        case Op::mov_imm: n = number(uint32_t(i.simm())); return;
        case Op::mov_w_pc: case Op::mov_l_pc: n = whole_.literal(function_.section, i, &v) ? number(v) : Word{}; return;
        case Op::mova: r0 = number(i.target()); return;
        case Op::add: result(n, add(n, m), n, m); return;
        case Op::add_imm: n = add(n, number(uint32_t(i.simm()))); return;
        case Op::sub: result(n, subtract(n, m), n, m); return;
        case Op::and_: result(n, and_words(n, m), n, m); return;
        case Op::or_: result(n, or_words(n, m), n, m); return;
        case Op::xor_: result(n, xor_words(n, m), n, m); return;
        case Op::not_: result(n, xor_words(m, number(0xFFFFFFFFu)), m, m); return;
        case Op::and_imm: result(r0, and_words(r0, number(i.uimm())), r0, r0); return;
        case Op::or_imm: result(r0, or_words(r0, number(i.uimm())), r0, r0); return;
        case Op::xor_imm: result(r0, xor_words(r0, number(i.uimm())), r0, r0); return;
        case Op::shll: case Op::shal: shifted(n.value << 1); return;
        case Op::shll2: shifted(n.value << 2); return;
        case Op::shll8: shifted(n.value << 8); return;
        case Op::shll16: shifted(n.value << 16); return;
        case Op::shlr: shifted(n.value >> 1); return;
        case Op::shlr2: shifted(n.value >> 2); return;
        case Op::shlr8: shifted(n.value >> 8); return;
        case Op::shlr16: shifted(n.value >> 16); return;
        case Op::shld: case Op::shad:
            if (n.kind == Word::number && m.kind == Word::number) n = number(i.op == Op::shld ? ops::integer::shld(n.value, m.value) : ops::integer::shad(n.value, m.value));
            else result(n, Word{}, n, m);
            return;
        case Op::swap_w: result(n, m.kind == Word::number ? number(m.value << 16 | m.value >> 16) : Word{}, m, m); return;
        case Op::extu_b: result(n, m.kind == Word::number ? number(m.value & 0xFF) : small, m, m); return;
        case Op::extu_w: result(n, m.kind == Word::number ? number(m.value & 0xFFFF) : small, m, m); return;
        case Op::movt: n = small; return;

        // The other bank of r0 to r7 may come with SR.
        case Op::ldc_sr: case Op::ldc_l_sr:
            if (i.op == Op::ldc_l_sr) m = add(m, number(4));
            for (unsigned k = 0; k < 8; ++k) s.r[k] = {};
            return;
        // Whoever answers does it at once, like a function that nobody can follow; it may leave FPSCR as it likes.
        case Op::trapa:
            for (unsigned k = 0; k < 8; ++k) { escape(s.r[k]); s.r[k] = {}; }
            s.r[kFpscr] = {};
            s.r[kFpul] = {};
            return;
        default: break;
    }

    // Everything else, by what the table says of it.
    const uint32_t flags = i.flags();
    const bool writes_n = (flags & isa::kWritesN) != 0;
    if ((flags & isa::kStore) && writes_n) { n = add(n, number(0u - 4u)); s.forget(n, 4); return; }          // the other sts.l, stc.l
    if ((flags & isa::kLoad) && (flags & isa::kWritesM)) { m = add(m, number(4)); return; }                  // the other lds.l, ldc.l
    if (!(flags & (isa::kLoad | isa::kFpu))) {
        const bool compares = (flags & isa::kWritesT) && !writes_n;
        if (has(i, 'm') && !compares) escape(m);
        if (has(i, 'n') && writes_n && has(i, 'm')) escape(n);
    }
    if (writes_n) n = {};
    if (flags & isa::kWritesR0) r0 = {};
}

}  // namespace nue::legacy::sh::recomp::modes
