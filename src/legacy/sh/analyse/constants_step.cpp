// What one instruction does to what is known of the registers. An instruction that is not here leaves an unknown in every register that the table says it writes (isa/table.inc).
#include "analyse/constants.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {

static constexpr uint32_t kAll = 0xFFFFFFFFu;
static constexpr size_t kMostWords = 32;                         // of what a function stores

static uint32_t extended(uint32_t v, unsigned bits, bool is_signed) {
    if (bits >= 32) return v;
    v &= (1u << bits) - 1;
    return is_signed && v >> (bits - 1) ? v | kAll << bits : v;
}

static std::optional<Value> sum(Value a, Value b) {
    if (b.known()) return plus(a, b.offset);
    if (a.known()) return plus(b, a.offset);
    if (a.symbol != b.symbol) return std::nullopt;
    const Value v{a.symbol, a.scale + b.scale, a.offset + b.offset};
    return v.scale ? v : number(v.offset);
}
static Value sum_or_lost(Value a, Value b) { return sum(a, b).value_or(Value{Constants::kLost, 1, 0}); }

uint32_t Constants::possible_bits(Value v) const {
    if (v.known()) return v.offset;
    const Symbol& y = symbols_[v.symbol];
    uint32_t bits = kAll;
    if (y.kind == Symbol::masked) bits = y.mask;
    else if ((y.kind == Symbol::load || y.kind == Symbol::widened) && !y.is_signed && y.bits < 32) bits = (1u << y.bits) - 1;
    else if (y.kind == Symbol::choice) { bits = 0; for (uint32_t n : y.numbers) bits |= n; }
    if (v.scale & (v.scale - 1)) return kAll;                    // not a shift
    if (uint64_t(bits) * v.scale > kAll) return kAll;
    bits *= v.scale;
    return (v.offset & bits) ? kAll : (bits | v.offset);         // no bit of the two meets: the sum has no carry
}

Value Constants::only_bits(State& s, uint32_t place, unsigned which, Value v, uint32_t mask) {
    if (v.known()) return number(v.offset & mask);
    const uint32_t bits = possible_bits(v) & mask;
    if (!bits) return number(0);
    if (!(possible_bits(v) & ~mask)) return v;
    Symbol y;
    y.kind = Symbol::masked;
    y.mask = bits;
    y.from = v;
    return define(s, place, which, std::move(y));
}

Value Constants::widen(State& s, uint32_t place, unsigned which, Value v, unsigned bits, bool is_signed) {
    if (v.known()) return number(extended(v.offset, bits, is_signed));
    const uint32_t same = (1u << (is_signed ? bits - 1 : bits)) - 1;                    // values that it leaves as they are
    if (!(possible_bits(v) & ~same)) return v;
    Symbol y = symbols_[v.symbol];
    if (y.kind == Symbol::load && y.bits == bits && v.scale == 1 && v.offset == 0) {    // what `mov.w` and `mov.b` load has a sign; the program wants it without, or once more with it
        if (y.is_signed == is_signed) return v;
        y.is_signed = is_signed;
        return define(s, place, which, std::move(y));
    }
    y = Symbol{};
    y.kind = Symbol::widened;
    y.bits = uint8_t(bits);
    y.is_signed = is_signed;
    y.from = v;
    return define(s, place, which, std::move(y));
}

Value Constants::right(State& s, uint32_t place, unsigned which, Value v, unsigned by) {
    if (v.known()) return number(v.offset >> by);
    Symbol y;
    y.kind = Symbol::masked;
    y.mask = possible_bits(v) >> by;
    y.from = v;
    return y.mask ? define(s, place, which, std::move(y)) : number(0);
}

std::optional<Constants::Access> Constants::access(const State& s, const Instruction& i) {
    const Value n = s.r[i.n & 15], m = s.r[i.m & 15], r0 = s.r[0], gbr = s.r[State::kGbr];
    const uint32_t d = i.displacement();
    const auto load = [](Value a, unsigned bytes) { return Access{a, uint8_t(bytes), false}; };
    const auto store = [](Value a, unsigned bytes) { return Access{a, uint8_t(bytes), true}; };
    switch (i.op) {
        case Op::mov_w_pc: case Op::mov_l_pc: return std::nullopt;                      // a literal is not an access of the program's
        case Op::mov_b_load: case Op::mov_b_load_inc: return load(m, 1);
        case Op::mov_w_load: case Op::mov_w_load_inc: case Op::mac_w: return load(m, 2);
        case Op::mov_l_load: case Op::mov_l_load_inc: case Op::mac_l: case Op::fmov_load: case Op::fmov_load_inc: return load(m, 4);
        case Op::mov_b_load_disp: return load(plus(m, d), 1);
        case Op::mov_w_load_disp: return load(plus(m, d), 2);
        case Op::mov_l_load_disp: return load(plus(m, d), 4);
        case Op::mov_b_load_r0: return load(sum_or_lost(m, r0), 1);
        case Op::mov_w_load_r0: return load(sum_or_lost(m, r0), 2);
        case Op::mov_l_load_r0: case Op::fmov_load_r0: return load(sum_or_lost(m, r0), 4);
        case Op::mov_b_load_gbr: return load(plus(gbr, d), 1);
        case Op::mov_w_load_gbr: return load(plus(gbr, d), 2);
        case Op::mov_l_load_gbr: return load(plus(gbr, d), 4);
        case Op::tst_b_gbr: return load(sum_or_lost(r0, gbr), 1);
        case Op::mov_b_store: case Op::tas_b: return store(n, 1);
        case Op::mov_w_store: return store(n, 2);
        case Op::mov_l_store: case Op::movca_l: return store(n, 4);
        case Op::mov_b_store_dec: return store(plus(n, 0u - 1), 1);
        case Op::mov_w_store_dec: return store(plus(n, 0u - 2), 2);
        case Op::mov_l_store_dec: return store(plus(n, 0u - 4), 4);
        case Op::mov_b_store_disp: return store(plus(n, d), 1);
        case Op::mov_w_store_disp: return store(plus(n, d), 2);
        case Op::mov_l_store_disp: return store(plus(n, d), 4);
        case Op::mov_b_store_r0: return store(sum_or_lost(n, r0), 1);
        case Op::mov_w_store_r0: return store(sum_or_lost(n, r0), 2);
        case Op::mov_l_store_r0: return store(sum_or_lost(n, r0), 4);
        case Op::mov_b_store_gbr: return store(plus(gbr, d), 1);
        case Op::mov_w_store_gbr: return store(plus(gbr, d), 2);
        case Op::mov_l_store_gbr: return store(plus(gbr, d), 4);
        case Op::and_b_gbr: case Op::or_b_gbr: case Op::xor_b_gbr: return store(sum_or_lost(r0, gbr), 1);
        // One register or a pair, by FPSCR.SZ: taken as a pair where that is the careful side.
        case Op::fmov_store: return store(n, 8);
        case Op::fmov_store_r0: return store(sum_or_lost(n, r0), 8);
        case Op::fmov_store_dec: return store(plus(n, 0u - 8), 8);
        default:                                                                        // lds.l, ldc.l; sts.l, stc.l
            if (i.is(isa::kLoad) && i.is(isa::kWritesM)) return load(m, 4);
            if (i.is(isa::kStore) && i.is(isa::kWritesN)) return store(plus(n, 0u - 4), 4);
            return std::nullopt;
    }
}

const Value* Constants::remembered(const State& s, Value address, uint8_t bytes) {
    if (address.symbol == kLost) return nullptr;
    for (const State::Word& w : s.memory) if (w.address == address && w.bytes == bytes) return &w.value;
    return nullptr;
}

void Constants::store(State& s, const Access& where, Value value) const {
    if (where.address.symbol == kLost) return;                   // somewhere. Not on what the function keeps on its stack, or it would not have kept it
    std::erase_if(s.memory, [&](const State::Word& w) {
        if (w.address.symbol != where.address.symbol || w.address.scale != where.address.scale) return false;
        return w.address.offset - where.address.offset < where.bytes || where.address.offset - w.address.offset < w.bytes;
    });
    if (s.memory.size() >= kMostWords) s.memory.erase(s.memory.begin());
    s.memory.push_back(State::Word{where.address, where.bytes, value});
}

// Loads and stores of general registers and of what goes to the stack with them. False: not one of them.
bool Constants::step_memory(State& s, const Instruction& i) {
    const std::optional<Access> where = access(s, i);
    if (!where) return false;
    const unsigned n = i.n & 15, m = i.m & 15;
    const uint32_t a = i.address;
    if (where->store) {
        Value value = {kLost, 1, 0};
        switch (i.op) {
            case Op::mov_b_store: case Op::mov_w_store: case Op::mov_l_store: case Op::mov_b_store_dec: case Op::mov_w_store_dec: case Op::mov_l_store_dec: case Op::mov_l_store_disp:
            case Op::mov_b_store_r0: case Op::mov_w_store_r0: case Op::mov_l_store_r0: value = s.r[m]; break;
            case Op::mov_b_store_disp: case Op::mov_w_store_disp: case Op::mov_b_store_gbr: case Op::mov_w_store_gbr: case Op::mov_l_store_gbr: case Op::movca_l: value = s.r[0]; break;
            case Op::stc_l_gbr: value = s.r[State::kGbr]; break;
            case Op::sts_l_macl: value = s.r[State::kMacl]; break;
            default: break;
        }
        store(s, *where, value);
        if (i.op == Op::fmov_store_dec) s.r[n] = unknown(s, a, n);                      // 4 or 8 less
        else if (i.is(isa::kWritesN)) s.r[n] = where->address;
        return true;
    }
    // Loads: first the address moves on, then the register is loaded (`mov.l @r1+,r1` keeps what it loaded).
    if (i.op == Op::mac_l || i.op == Op::mac_w) {
        s.r[n] = plus(s.r[n], where->bytes);
        s.r[m] = plus(s.r[m], where->bytes);
        s.r[State::kMacl] = unknown(s, a, State::kMacl);
        return true;
    }
    if (i.op == Op::fmov_load_inc) { s.r[m] = unknown(s, a, m); return true; }
    if (i.is(isa::kWritesM)) s.r[m] = plus(where->address, where->bytes);
    unsigned to = n;
    if (i.op == Op::ldc_l_gbr) to = State::kGbr;
    else if (i.op == Op::lds_l_macl) to = State::kMacl;
    else if (i.is(isa::kWritesR0)) to = 0;
    else if (!i.is(isa::kWritesN)) return true;                                         // lds.l to PR and the others, tst.b
    const unsigned bits = where->bytes * 8u;
    if (const Value* kept = remembered(s, where->address, where->bytes)) {
        const Value v = *kept;
        if (bits == 32) { if (v.symbol != kLost) { s.r[to] = v; return true; } }
        else if (v.known()) { s.r[to] = number(extended(v.offset, bits, true)); return true; }
        else if (const Symbol& y = symbols_[v.symbol]; !(possible_bits(v) & ~((1u << (bits - 1)) - 1)) || (y.kind == Symbol::load && y.bits == bits && y.is_signed && v.scale == 1 && v.offset == 0)) { s.r[to] = v; return true; }
    }
    Symbol y;
    y.kind = Symbol::load;
    y.bits = uint8_t(bits);
    y.is_signed = bits < 32;
    y.from = where->address;
    s.r[to] = define(s, a, to, std::move(y));
    return true;
}

void Constants::step(State& s, const Instruction& i, const Instruction* branch) {
    const unsigned n = i.n & 15, m = i.m & 15;
    const uint32_t a = i.address;
    const Value vn = s.r[n], vm = s.r[m];
    if (i.is(isa::kWritesT)) s.t = {};
    if (i.is(isa::kPcRelative)) {                                // in a slot the program counter is the destination's, which may not be known
        const bool lost = branch && (branch->is(isa::kIndirect) || branch->is(isa::kReturn));
        const uint32_t address = i.target_from(branch && !lost ? branch->target() - 2 : a);
        if (i.op == Op::mova) { s.r[0] = lost ? unknown(s, a, 0) : number(address); return; }
        const uint32_t bytes = i.op == Op::mov_l_pc ? 4 : 2;
        if (lost || !map_.holds(address, bytes)) s.r[n] = unknown(s, a, n);
        else s.r[n] = number(bytes == 4 ? map_.word(address) : extended(map_.half(address), 16, true));
        return;
    }
    if (step_memory(s, i)) return;
    const auto of_two = [&](uint32_t (*f)(uint32_t, uint32_t)) { return vn.known() && vm.known() ? number(f(vn.offset, vm.offset)) : unknown(s, a, n); };
    const auto compare = [&](State::Compare::Kind kind) { s.t.kind = kind; s.t.n = vn; s.t.m = vm; };
    // `or` and `xor` with bits that the other number cannot have are a sum: an address made of a base and an index.
    const auto joined = [&](unsigned to, Value v, Value w, bool exclusive) {
        if (v.known() && w.known()) return number(exclusive ? v.offset ^ w.offset : v.offset | w.offset);
        if (v.known()) std::swap(v, w);
        if (w.known() && !(possible_bits(v) & w.offset)) return plus(v, w.offset);
        return unknown(s, a, to);
    };
    const auto product = [&](uint32_t most) {
        const bool fits = most == kAll || (!(possible_bits(vn) & ~most) && !(possible_bits(vm) & ~most));
        s.r[State::kMacl] = fits && vm.known() ? times(vn, vm.offset) : fits && vn.known() ? times(vm, vn.offset) : unknown(s, a, State::kMacl);
    };
    switch (i.op) {
        case Op::mov_reg: s.r[n] = vm; return;
        case Op::mov_imm: s.r[n] = number(uint32_t(i.simm())); return;
        case Op::add_imm: s.r[n] = plus(vn, uint32_t(i.simm())); return;
        case Op::add: { const auto v = sum(vn, vm); s.r[n] = v ? *v : unknown(s, a, n); return; }
        case Op::sub: { const auto v = sum(vn, times(vm, kAll)); s.r[n] = v ? *v : unknown(s, a, n); return; }
        case Op::neg: s.r[n] = times(vm, kAll); return;
        case Op::dt: s.r[n] = plus(vn, kAll); return;
        case Op::and_:
            if (vm.known()) s.r[n] = only_bits(s, a, n, vn, vm.offset);
            else if (vn.known()) s.r[n] = only_bits(s, a, n, vm, vn.offset);
            else s.r[n] = unknown(s, a, n);
            return;
        case Op::and_imm: s.r[0] = only_bits(s, a, 0, s.r[0], i.uimm()); return;
        case Op::or_: s.r[n] = joined(n, vn, vm, false); return;
        case Op::xor_: s.r[n] = n == m ? number(0) : joined(n, vn, vm, true); return;
        case Op::or_imm: s.r[0] = joined(0, s.r[0], number(i.uimm()), false); return;
        case Op::xor_imm: s.r[0] = joined(0, s.r[0], number(i.uimm()), true); return;
        case Op::not_: s.r[n] = plus(times(vm, kAll), kAll); return;                    // -x - 1
        case Op::shll: case Op::shal: s.r[n] = times(vn, 2); return;
        case Op::shll2: s.r[n] = times(vn, 4); return;
        case Op::shll8: s.r[n] = times(vn, 1u << 8); return;
        case Op::shll16: s.r[n] = times(vn, 1u << 16); return;
        case Op::shlr: s.r[n] = right(s, a, n, vn, 1); return;
        case Op::shlr2: s.r[n] = right(s, a, n, vn, 2); return;
        case Op::shlr8: s.r[n] = right(s, a, n, vn, 8); return;
        case Op::shlr16: s.r[n] = right(s, a, n, vn, 16); return;
        case Op::shar:
            if (vn.known()) s.r[n] = number(vn.offset >> 1 | (vn.offset & 0x80000000u));
            else s.r[n] = possible_bits(vn) >> 31 ? unknown(s, a, n) : right(s, a, n, vn, 1);
            return;
        case Op::shad: case Op::shld: {
            if (!vm.known()) { s.r[n] = unknown(s, a, n); return; }
            const uint32_t by = vm.offset & 31;
            if (!(vm.offset >> 31)) { s.r[n] = times(vn, 1u << by); return; }
            const bool sign = i.op == Op::shad && (vn.known() ? vn.offset >> 31 != 0 : possible_bits(vn) >> 31 != 0);
            if (by == 0) s.r[n] = !sign ? number(0) : vn.known() ? number(kAll) : unknown(s, a, n);                  // to the right by 32
            else if (!sign) s.r[n] = right(s, a, n, vn, 32 - by);
            else s.r[n] = vn.known() ? number(vn.offset >> (32 - by) | kAll << by) : unknown(s, a, n);
            return;
        }
        case Op::extu_b: s.r[n] = widen(s, a, n, vm, 8, false); return;
        case Op::extu_w: s.r[n] = widen(s, a, n, vm, 16, false); return;
        case Op::exts_b: s.r[n] = widen(s, a, n, vm, 8, true); return;
        case Op::exts_w: s.r[n] = widen(s, a, n, vm, 16, true); return;
        case Op::swap_b: s.r[n] = vm.known() ? number((vm.offset & 0xFFFF0000u) | (vm.offset >> 8 & 0xFF) | (vm.offset & 0xFF) << 8) : unknown(s, a, n); return;
        case Op::swap_w: s.r[n] = vm.known() ? number(vm.offset >> 16 | vm.offset << 16) : unknown(s, a, n); return;
        case Op::xtrct: s.r[n] = of_two([](uint32_t x, uint32_t y) { return x >> 16 | y << 16; }); return;
        case Op::movt: { Symbol y; y.kind = Symbol::masked; y.mask = 1; s.r[n] = define(s, a, n, std::move(y)); return; }
        case Op::cmp_hs: compare(State::Compare::hs); return;
        case Op::cmp_hi: compare(State::Compare::hi); return;
        case Op::cmp_ge: compare(State::Compare::ge); return;
        case Op::cmp_gt: compare(State::Compare::gt); return;
        case Op::stc_gbr: s.r[n] = s.r[State::kGbr]; return;
        case Op::ldc_gbr: s.r[State::kGbr] = vm; return;
        case Op::mul_l: case Op::dmuls_l: case Op::dmulu_l: product(kAll); return;
        case Op::muls_w: product(0x7FFF); return;
        case Op::mulu_w: product(0xFFFF); return;
        case Op::sts_macl: s.r[n] = s.r[State::kMacl]; return;
        case Op::lds_macl: s.r[State::kMacl] = vm; return;
        case Op::clrmac: s.r[State::kMacl] = number(0); return;
        case Op::trapa: called(s, a); return;                    // whoever answers it has the caller's registers to use
        default:
            if (i.is(isa::kWritesN)) s.r[n] = unknown(s, a, n);
            if (i.is(isa::kWritesM)) s.r[m] = unknown(s, a, m);
            if (i.is(isa::kWritesR0)) s.r[0] = unknown(s, a, 0);
            return;
    }
}

}  // namespace nue::legacy::sh::recomp::discovery
