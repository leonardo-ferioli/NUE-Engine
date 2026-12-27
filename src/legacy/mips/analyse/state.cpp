// Copyright (c) 2024 Wiseguy (N64Recomp, MIT) for the approach; see state.hpp.
#include "analyse/state.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::mips::recomp::analyser {

namespace {
constexpr unsigned kGp = 28, kSp = 29, kRa = 31;
constexpr uint32_t kLargestMask = 4096;                  // a mask that lets more through than this says nothing about a table
constexpr size_t kStackWords = 48;                       // of a frame that are remembered: the index of a switch is kept close to where it is used
constexpr uint32_t kScratch = 0x8300FFFEu;               // at, v0, v1, a0 to a3, t0 to t9, ra: what a call may change

bool initial(const Value& v) { return v.kind == Value::unknown && v.root < 32 && v.add == 0; }
Value number(uint32_t n) { Value v; v.kind = Value::constant; v.add = n; return v; }

void put(State& s, uint32_t offset, const Value& v) {
    for (auto& slot : s.stack) if (slot.first == offset) { slot.second = v; return; }
    if (s.stack.size() == kStackWords) s.stack.erase(s.stack.begin());
    s.stack.emplace_back(offset, v);
}
}  // namespace

State Tracker::entry() const {
    State s;
    s.r[0] = number(0);
    for (unsigned n = 1; n < 32; ++n) s.r[n].root = n;
    if (image_.program.gp) s.r[kGp] = number(image_.program.gp);
    return s;
}

State Tracker::nothing() {
    State s = entry();
    for (unsigned n = 1; n < 32; ++n) if (n != kGp) s.r[n] = fresh();
    return s;
}

Value Tracker::same_as_before(uint32_t operation, const Value& v) {
    if (v.kind != Value::unknown) return fresh();
    const std::tuple<uint32_t, uint32_t, uint32_t> key(operation, v.root, v.add);
    const auto [it, first] = results_.try_emplace(key, next_);
    if (first) ++next_;
    Value out;
    out.root = it->second;
    return out;
}

Value Tracker::sum(const Value& a, const Value& b) {
    const bool swapped = a.kind != Value::constant;
    const Value& c = swapped ? b : a;
    Value v = swapped ? a : b;
    if (c.kind != Value::constant) return fresh();
    switch (v.kind) {
    case Value::constant: v.memory |= c.memory; v.flag = false; break;
    case Value::unknown: case Value::indexed: case Value::loaded: break;
    case Value::scaled: v.kind = Value::indexed; v.add = 0; break;
    default: return fresh();
    }
    v.add += c.add;
    return v;
}

Value Tracker::load(State& s, const Instruction& i, bool word) {
    const Value& base = s.r[i.rs()];
    const uint32_t offset = uint32_t(i.simm());
    if (base.kind == Value::unknown && base.root == kSp) {
        for (const auto& slot : s.stack) if (slot.first == base.add + offset) return slot.second;
        return fresh();
    }
    if (!word) return fresh();
    if (base.kind == Value::indexed) {
        Value v = base;
        v.kind = Value::loaded;
        v.table = base.add + offset;
        v.add = 0;
        return v;
    }
    uint32_t w = 0;
    if (base.kind == Value::constant && image_.any_word(base.add + offset, &w)) {          // a table of addresses that position-independent code goes through
        Value v = number(w);
        v.memory = true;
        return v;
    }
    return fresh();
}

bool Tracker::odd(const State& s, const Instruction& i) {
    // at, v0, v1, t4 to t7, s0 to s7, t8, k0, k1, fp: nothing that a caller passes
    constexpr uint32_t kNothing = 0x4DFFF00Eu;
    uint32_t mask = i.reads() & kNothing;
    const Value& base = s.r[i.rs()];
    if (i.descriptor->doesStore && base.kind == Value::unknown && base.root == kSp) mask &= ~(1u << i.rt());      // a saved register goes to the stack
    for (; mask; mask &= mask - 1) {
        const unsigned n = unsigned(std::countr_zero(mask));
        if (initial(s.r[n]) && s.r[n].root == n) return true;
    }
    return false;
}

Tracker::Seen Tracker::step(State& s, const Instruction& i) {
    Seen seen;
    seen.odd = odd(s, i);
    const unsigned op = i.op(), fn = i.function(), sa = i.sa();
    const Value rs = s.r[i.rs()], rt = s.r[i.rt()];
    const bool wide = has_64_bits(i.profile);
    const auto finish_address = [&](Value v) {
        if (v.flag) { seen.formed = true; seen.address = v.add; }
        v.flag = false;
        return v;
    };

    if (i.descriptor->doesDereference && (rs.kind == Value::constant || rs.kind == Value::indexed)) {
        seen.touched = true;
        seen.address = (rs.add + uint32_t(i.simm())) & ~3u;
    }
    if (i.descriptor->doesStore && rs.kind == Value::unknown && rs.root == kSp) {
        const uint32_t offset = rs.add + uint32_t(i.simm());
        const bool whole = op == 0x2B || (wide && op == 0x3F) || (i.profile == Profile::r5900 && op == 0x1F);
        put(s, whole ? offset : offset & ~3u, whole ? rt : fresh());
        if (whole && return_address(rt)) s.kept_ra = true;
    }

    const uint32_t written = i.writes();
    if (!written) return seen;
    const unsigned to = unsigned(std::countr_zero(written));
    // an operation on one register: the same number again when it is done again. The key is the instruction without its registers
    const auto alone = [&] {
        const uint32_t reads = i.reads();
        if (std::popcount(reads) != 1 || i.descriptor->doesDereference || (op >= 0x10 && op <= 0x13)) return fresh();
        return same_as_before(i.word & (op == 0 ? 0xFC0007FFu : 0xFC00FFFFu), s.r[std::countr_zero(reads)]);
    };
    const auto at_most = [&](const Value& v, uint32_t count) { if (v.kind == Value::unknown && count <= kLargestMask) s.know({v.root, v.add, count, true}); };
    const auto times_four = [&](Value v, uint32_t index) { v.kind = Value::scaled; v.index = index; v.add = 0; return v; };

    Value v;
    if (std::popcount(written) != 1) {
        v = fresh();
    } else if (op == 0) switch (fn) {
    case 0x00: case 0x38:                                                                 // sll, dsll
        if (sa == 0) v = rt;
        else if (rt.kind == Value::constant && fn == 0) { v = rt; v.add <<= sa; v.flag = false; }
        else if (sa == 2 && rt.kind == Value::unknown) v = times_four(rt, rt.add);
        else v = alone();
        break;
    case 0x02:                                                                            // srl; its rotating form on the PSP has rs = 1
        v = alone();
        if (sa && i.rs() == 0) at_most(v, sa >= 20 ? 1u << (32 - sa) : ~0u);
        break;
    case 0x3A: case 0x3B: v = wide && sa == 30 && rt.kind == Value::upper ? times_four(rt, rt.add) : alone(); break;      // dsrl, dsra
    case 0x3C: if (sa == 0 && rt.kind == Value::unknown) { v = rt; v.kind = Value::upper; } else v = alone(); break;       // dsll32
    case 0x3E: case 0x3F: if (sa == 0 && rt.kind == Value::upper) { v = rt; v.kind = Value::unknown; } else v = alone(); break;       // dsrl32, dsra32
    case 0x20: case 0x21: case 0x2C: case 0x2D: v = i.rt() == 0 ? rs : i.rs() == 0 ? rt : sum(rs, rt); break;             // add, addu, dadd, daddu
    case 0x22: case 0x23: case 0x2E: case 0x2F: {                                         // sub, subu, dsub, dsubu
        Value minus = rt;
        minus.add = 0u - minus.add;
        v = i.rt() == 0 ? rs : rt.kind == Value::constant ? sum(rs, minus) : fresh();
        break;
    }
    case 0x25: v = i.rt() == 0 ? rs : i.rs() == 0 ? rt : fresh(); break;                  // or
    case 0x2A: case 0x2B:                                                                 // slt, sltu
        if (rt.kind == Value::constant && !rt.memory && rs.kind == Value::unknown) { v = rs; v.kind = Value::below; v.index = rs.add; v.table = rt.add; }
        else if (rs.kind == Value::constant && !rs.memory && rt.kind == Value::unknown) { v = rt; v.kind = Value::below; v.index = rt.add; v.table = rs.add + 1; v.flag = true; }
        else v = fresh();
        break;
    default: v = fresh(); break;
    } else switch (op) {
    case 0x08: case 0x09: case 0x18: case 0x19: {                                         // addi, addiu, daddi, daddiu
        const Value low = number(uint32_t(i.simm()));
        v = rs.kind == Value::constant && rs.flag ? finish_address([&] { Value whole = rs; whole.add += low.add; return whole; }()) : sum(rs, low);
        break;
    }
    case 0x0A: case 0x0B:                                                                 // slti, sltiu. The signed one guards a table too, after a test for negative numbers
        if (rs.kind == Value::unknown && i.simm() > 0) { v = rs; v.kind = Value::below; v.index = rs.add; v.table = uint32_t(i.simm()); }
        else v = fresh();
        break;
    case 0x0C: {                                                                          // andi
        const uint32_t mask = i.imm();
        if (rs.kind == Value::constant) { v = rs; v.add &= mask; v.flag = false; break; }
        v = alone();
        if (mask && !(mask & 3)) {                                                        // an index that is scaled already
            at_most(v, mask / 4 + 1);
            v = times_four(v, 0);
        } else {
            at_most(v, mask + 1);
        }
        break;
    }
    case 0x0D:                                                                            // ori
        if (rs.kind == Value::constant) v = finish_address([&] { Value whole = rs; whole.add |= i.imm(); return whole; }());
        else v = alone();
        break;
    case 0x0E:                                                                            // xori
        if (rs.kind == Value::below && i.imm() == 1) { v = rs; v.flag = !v.flag; }
        else v = alone();
        break;
    case 0x0F: v = number(i.imm() << 16); v.flag = true; break;                           // lui
    case 0x23: v = load(s, i, true); break;                                               // lw
    case 0x27: v = wide ? load(s, i, true) : fresh(); break;                              // lwu
    case 0x37: v = wide ? load(s, i, false) : fresh(); break;                             // ld
    case 0x1E: v = i.profile == Profile::r5900 ? load(s, i, false) : fresh(); break;      // lq
    default:
        v = i.descriptor->doesDereference ? fresh() : alone();
        if (i.profile == Profile::allegrex && op == 0x1F && fn == 0) at_most(v, i.rd() < 12 ? 2u << i.rd() : ~0u);        // ext: rd is the number of bits less one
        break;
    }

    for (uint32_t left = written; left; left &= left - 1) {
        const unsigned n = unsigned(std::countr_zero(left));
        s.r[n] = n == to ? v : fresh();
    }
    if (to != kRa && return_address(v)) s.kept_ra = true;
    if (to == kSp && v.kind == Value::unknown && v.root == kSp && v.add != 0) s.framed = true;
    return seen;
}

void Tracker::link(State& s, unsigned reg, uint32_t back) const { if (reg) s.r[reg] = number(back); }

void Tracker::called(State& s) {
    for (uint32_t left = kScratch; left; left &= left - 1) {
        const unsigned n = unsigned(std::countr_zero(left));
        // Hand-written code keeps its way back in a scratch register when it knows that what it calls leaves it alone. Who uses such a register after a call knows.
        if (n >= 4 && n != kRa && return_address(s.r[n])) continue;
        s.r[n] = fresh();
    }
    std::erase_if(s.stack, [](const auto& slot) { return !initial(slot.second); });       // the callee may have been given their addresses; registers that were saved stay what they are
}

Tracker::Test Tracker::test(const State& s, const Instruction& i) {
    Test t;
    bool when_set = false;                                                                // taken when the register is not 0
    unsigned reg = 0;
    switch (i.op()) {
    case 0x04: case 0x14: reg = i.rt() == 0 ? i.rs() : i.rs() == 0 ? i.rt() : 0; break;                        // beq, beql
    case 0x05: case 0x15: reg = i.rt() == 0 ? i.rs() : i.rs() == 0 ? i.rt() : 0; when_set = true; break;       // bne, bnel
    case 0x06: case 0x16: reg = i.rs(); break;                                                                 // blez: of a 0 or a 1
    case 0x07: case 0x17: reg = i.rs(); when_set = true; break;                                                // bgtz
    default: break;
    }
    const Value& v = s.r[reg];
    if (!reg || v.kind != Value::below) return t;
    t.known = true;
    t.when_taken = when_set != v.flag;
    t.bound = {v.root, v.index, v.table, false};
    return t;
}

}  // namespace nue::legacy::mips::recomp::analyser
