// What one instruction does to a state of the machine.
#include "analyse/machine.hpp"

#include <algorithm>
#include <span>

namespace nue::legacy::ppc::tool::analysis {
namespace {

Value plus(Value v, uint32_t n) {
    if (v.kind != Value::Index || v.shift != 0 || v.add != 0) { v.add += n; return v; }
    v.bias = int32_t(uint32_t(v.bias) + n);
    if (v.low == kLowest && v.high == kHighest) return v;
    const int64_t low = int64_t(v.low) + int32_t(n), high = int64_t(v.high) + int32_t(n);
    const bool fits = low >= kLowest && high <= kHighest;
    v.low = fits ? int32_t(low) : kLowest;
    v.high = fits ? int32_t(high) : kHighest;
    v.checked = v.checked && fits;
    return v;
}
// A number stays apart from the index it is added to: it is the table, and the other says which of its entries.
bool sum(const Value& x, const Value& y, Value& to) {
    if (x.kind == Value::Number || y.kind == Value::Number) {
        const Value &n = x.kind == Value::Number ? x : y, &other = x.kind == Value::Number ? y : x;
        if (other.kind == Value::None) return false;
        to = other;
        to.add += n.add;
        to.presumed = other.presumed || n.presumed;
        return true;
    }
    if (x.kind != Value::Index || !same(x, y) || x.add != 0 || x.shift >= 31) return false;
    to = x;                                                                     // add r5, r3, r3
    ++to.shift;
    return true;
}
Value shifted(Value v, uint32_t up) {
    v.shift = uint8_t(v.shift + up);
    v.add <<= up;
    return v;
}
bool plain(const Value& v) { return v.shift == 0 && v.add == 0; }
Value with_presumed(uint32_t n, bool presumed) {
    Value v = number(n);
    v.presumed = presumed;
    return v;
}
}  // namespace

Value Machine::address(const State& s, const Insn& i, const Access& a) const {
    if (linked(i)) return {};
    const bool from_zero = i.ra() == 0 && !a.update;
    if (a.offset == Access::Indexed) {
        if (from_zero) return s.v[i.rb()];
        Value v;
        return sum(s.v[i.ra()], s.v[i.rb()], v) ? v : Value{};
    }
    const uint32_t offset = uint32_t(offset_of(i, a));
    return from_zero ? number(offset) : plus(s.v[i.ra()], offset);
}

// What a load puts into a general register, when that can be told.
bool Machine::load(const State& s, const Insn& i, const Access& a, const Value& from, Value& v) const {
    const Program& p = unit_.program;
    if (unit_.cpu->mode64 && i.rd() == 2 && i.ra() == 1 && p.r2) { v = number(p.r2); return true; }            // ld r2, 40(r1): the TOC comes back after a call
    int32_t offset = 0, top = 0;
    if (of_stack(from, offset)) {
        if (a.bytes < 4) return false;
        if (of_stack(s.v[1], top) && top != 0 && offset == top) { v = unknown(name(function_, 1, Entered)); return true; }     // the back chain
        const auto slot = std::find_if(s.slots.begin(), s.slots.end(), [&](const Slot& o) { return o.offset == offset && o.bytes == a.bytes; });
        if (slot == s.slots.end()) return false;
        v = with_presumed(slot->number, true);
        return true;
    }
    if (from.kind == Value::Number) {
        const std::span<const uint8_t> bytes = p.bytes(from.add, a.bytes);
        const Section* section = p.find(from.add);
        if (bytes.empty() || !section) return false;
        uint64_t raw = 0;
        for (const uint8_t b : bytes) raw = raw << 8 | b;
        if (raw >> 32 != 0) return false;                                       // a pointer of 64 bits has nothing up there
        const uint32_t n = a.sign && a.bytes == 2 ? uint32_t(int32_t(int16_t(raw))) : uint32_t(raw);
        // The TOC, and the second small data area of the 750 family, hold constants, wherever their section lies. Of anything else that can be written, a word that is an
        // address of the image is taken for a pointer that stays, with a doubt; a small number is a variable.
        const bool constant = !section->write || (a.offset != Access::Indexed && i.ra() == 2 && p.r2 != 0 && s.v[2].kind == Value::Number && s.v[2].add == p.r2);
        if (!constant && (a.bytes < 4 || !p.find(n))) return false;
        v = with_presumed(n, from.presumed || !constant);
        return true;
    }
    if (from.kind == Value::Index && from.add != 0 && a.bytes <= 4 && from.shift <= 4 && a.bytes <= 1u << from.shift) {
        if (!p.find(from.add + (from.low > 0 ? uint32_t(from.low) << from.shift : 0u))) return false;
        v = from;
        v.kind = Value::Entry;
        v.table = from.add;
        v.stride = from.shift;
        v.width = a.bytes;
        v.sign = a.sign;
        v.shift = 0;
        v.add = 0;
        return true;
    }
    return false;
}

void Machine::store(State& s, const Insn& i, const Access& a, const Value& to) const {
    int32_t offset = 0;
    if (!of_stack(to, offset)) return;
    const int64_t begin = offset, end = begin + a.bytes;
    std::erase_if(s.slots, [&](const Slot& o) { return begin < int64_t(o.offset) + o.bytes && o.offset < end; });
    const Value& from = s.v[i.rd()];
    if (a.general && a.bytes >= 4 && from.kind == Value::Number && s.slots.size() < 32) s.slots.push_back({offset, a.bytes, from.add});
}

void Machine::move(State& s, const Insn& i, const Access& a) const {
    const uint32_t at = i.address, d = i.rd();
    const Value to = address(s, i, a);
    if (a.store) store(s, i, a, to);
    const bool loads = a.general && !a.store;
    Value v;
    const bool told = loads && load(s, i, a, to, v), lost = a.update && to.kind == Value::None;
    const bool fresh = (loads && !told) || lost;
    if (fresh) renew(s, at);
    const auto settle = [&](const Value& known, uint32_t reg) { return fresh && made_at(known, at) ? unknown(name(at, reg, Defined)) : known; };
    if (loads) {
        const bool small = a.bytes < 4;
        const int32_t high = small ? (a.sign ? 0x7FFF : (1 << 8 * a.bytes) - 1) : kHighest, low = small ? (a.sign ? -0x8000 : 0) : kLowest;
        s.v[d] = told ? settle(v, d) : unknown(name(at, d, Defined), low, high);
    }
    if (a.update) s.v[i.ra()] = lost ? unknown(name(at, i.ra(), Defined)) : settle(to, i.ra());             // the address wins, as it does on the processors
}

// rA = the bits first to last (0 is the highest) of rS turned to the left. Of 32 bits.
void Machine::rotate(State& s, const Insn& i, uint32_t shift, uint32_t first, uint32_t last) const {
    const uint32_t a = i.ra();
    const Value from = s.v[i.rd()];
    if (first > last) return define(s, i, a);
    const uint32_t bits = last - first + 1, up = 31 - last, kept = bits == 32 ? ~0u : (1u << bits) - 1;
    if (from.kind == Value::Number) {
        const uint32_t turned = shift ? from.add << shift | from.add >> (32 - shift) : from.add;
        s.v[a] = with_presumed(turned & kept << up, from.presumed);
        return;
    }
    if (shift == up && from.shift + up < 32) {                                  // the lowest `bits` bits, moved up
        const bool nothing_lost = bits + up == 32 || (from.kind == Value::Index && plain(from) && from.low >= 0 && uint32_t(from.high) <= kept) ||
                                  (from.kind == Value::Entry && plain(from) && !from.sign && 8u * from.width <= bits);
        if (nothing_lost) { s.v[a] = shifted(from, up); return; }
    }
    if (bits == 32) return define(s, i, a);
    define(s, i, a, 0, int32_t(kept));                                          // a field of it: a number of its own, moved up
    s.v[a].shift = uint8_t(up);
}

void Machine::compare(State& s, const Insn& i) const {
    Fact& f = s.cr[i.crfd()];
    f = {};
    const bool sign = i.op == Op::cmp || i.op == Op::cmpi;
    int32_t limit = 0;
    if (i.op == Op::cmpi) limit = i.simm();
    else if (i.op == Op::cmpli) limit = int32_t(i.uimm());
    else if (s.v[i.rb()].kind == Value::Number && !s.v[i.rb()].presumed) limit = int32_t(s.v[i.rb()].add);
    else return;
    const Value& left = s.v[i.ra()];
    if ((!sign && limit < 0) || left.kind != Value::Index || !plain(left)) return;
    f = {left.symbol, left.bias, limit, sign, true};
}

// What this machine has no rule for: the registers it writes are unknown.
void Machine::other(State& s, const Insn& i) const {
    const uint32_t at = i.address;
    switch (i.op) {
        case Op::lmw:
            renew(s, at);
            for (uint32_t n = i.rd(); n < 32; ++n) s.v[n] = unknown(name(at, n, Defined));
            return;
        case Op::lswi: case Op::lswx:                                           // as many registers as there are bytes, round the end of the file
            renew(s, at);
            for (uint32_t n = 0; n < 32; ++n) if (n != 1 && n != 2 && n != 13) s.v[n] = unknown(name(at, n, Defined));
            return;
        case Op::stmw: case Op::stswi: case Op::stswx: s.slots.clear(); return;
        case Op::stwcx_rc: case Op::stdcx_rc: s.cr[0] = {}; return;
        case Op::ecowx: return;
        default: break;
    }
    const OpInfo& o = info(i.op);
    bool to_d = false, to_a = false, from_s = false;
    for (const Field f : o.operands) {
        if (f == Field::none) break;
        if (f == Field::rD) to_d = true;
        if (f == Field::rA) to_a = true;
        if (f == Field::rS) from_s = true;
        if (f == Field::crfD) s.cr[i.crfd()] = {};
        if (f == Field::crbD) s.cr[i.rd() >> 2] = {};
        if (f == Field::crm) s.cr.fill({});
    }
    if (to_d) define(s, i, i.rd());
    else if (from_s && to_a) define(s, i, i.ra());                              // logical, shift: from rS to rA. Stores have rules above
    if ((o.modifiers & kRc) && i.record()) s.cr[0] = s.cr[1] = {};
    if ((o.modifiers & kRcAv) && i.record_vector()) s.cr[6] = {};
}

void Machine::step(State& s, const Insn& i) const {
    const uint32_t d = i.rd(), a = i.ra(), b = i.rb();
    if (const Access* x = access(i.op)) return move(s, i, *x);
    if (linked(i)) return other(s, i);                                          // the game's linker writes the number
    const auto record = [&](uint32_t reg) {                                     // an instruction with a dot compares its result with 0
        const Value& v = s.v[reg];
        s.cr[0] = {};
        if (v.kind == Value::Index && plain(v)) s.cr[0] = {v.symbol, v.bias, 0, true, true};
    };
    switch (i.op) {
        case Op::addi: s.v[d] = a == 0 ? number(uint32_t(i.simm())) : plus(s.v[a], uint32_t(i.simm())); return;
        case Op::addis: s.v[d] = a == 0 ? number(i.uimm() << 16) : plus(s.v[a], i.uimm() << 16); return;
        case Op::addic: s.v[d] = plus(s.v[a], uint32_t(i.simm())); return;
        case Op::addic_rc: s.v[d] = plus(s.v[a], uint32_t(i.simm())); return record(d);
        case Op::ori: case Op::oris: {
            const uint32_t bits = i.op == Op::ori ? i.uimm() : i.uimm() << 16;
            if (s.v[d].kind == Value::Number) s.v[a] = with_presumed(s.v[d].add | bits, s.v[d].presumed);
            else if (bits == 0) s.v[a] = s.v[d];
            else define(s, i, a);
            return;
        }
        case Op::or_:
            if (d == b) s.v[a] = s.v[d];                                        // mr
            else if (s.v[d].kind == Value::Number && s.v[b].kind == Value::Number) s.v[a] = with_presumed(s.v[d].add | s.v[b].add, s.v[d].presumed || s.v[b].presumed);
            else define(s, i, a);
            if (i.record()) record(a);
            return;
        case Op::andi_rc: define(s, i, a, 0, int32_t(i.uimm())); return record(a);
        case Op::add: {
            Value v;
            if (sum(s.v[a], s.v[b], v)) s.v[d] = v;
            else define(s, i, d);
            if (i.record()) record(d);
            return;
        }
        case Op::subf: case Op::subfc:                                          // rB - rA
            if (s.v[a].kind == Value::Number) {
                Value v = plus(s.v[b], 0u - s.v[a].add);
                v.presumed = v.presumed || s.v[a].presumed;
                s.v[d] = v;
            } else define(s, i, d);
            if (i.record()) record(d);
            return;
        case Op::extsw:                                                         // the low 32 bits, which is all that is followed here, stay
            s.v[a] = s.v[d];
            if (i.record()) record(a);
            return;
        case Op::extsb: case Op::extsh: {
            const uint32_t bytes = i.op == Op::extsb ? 1 : 2;
            const int32_t limit = 1 << (8 * bytes - 1);
            const Value v = s.v[d];
            if (v.kind == Value::Number) s.v[a] = with_presumed(bytes == 1 ? uint32_t(int32_t(int8_t(v.add))) : uint32_t(int32_t(int16_t(v.add))), v.presumed);
            else if (v.kind == Value::Entry && plain(v) && v.width == bytes) { s.v[a] = v; s.v[a].sign = true; }
            else if (v.kind == Value::Index && plain(v) && v.low >= -limit && v.high < limit) s.v[a] = v;
            else define(s, i, a, -limit, limit - 1);
            if (i.record()) record(a);
            return;
        }
        case Op::rlwinm:
            rotate(s, i, b, i.rc(), i.me());
            if (i.record()) record(a);
            return;
        case Op::rldicl: case Op::rldicr: case Op::rldic: {                     // of the 64 bits only the low 32 are followed
            const uint32_t shift = uint32_t(i.operand(Field::SH64)), edge = uint32_t(i.operand(i.op == Op::rldicr ? Field::ME64 : Field::MB64));
            if (i.op == Op::rldicr && shift < 32 && edge == 63 - shift) rotate(s, i, shift, 0, 31 - shift);
            else if (i.op == Op::rldic && shift < 32 && edge <= 63 - shift) rotate(s, i, shift, edge > 32 ? edge - 32 : 0, 31 - shift);
            else if (i.op == Op::rldicl && shift == 0) rotate(s, i, 0, edge > 32 ? edge - 32 : 0, 31);
            else define(s, i, a);
            if (i.record()) record(a);
            return;
        }
        case Op::cmp: case Op::cmpi: case Op::cmpl: case Op::cmpli: return compare(s, i);
        case Op::mtspr:
            if (i.spr() == 9) s.v[kCtr] = s.v[d];
            if (i.spr() == 8) s.v[kLink] = s.v[d];
            return;
        case Op::mfspr:
            if (i.spr() == 9) s.v[d] = s.v[kCtr];
            else if (i.spr() == 8) s.v[d] = s.v[kLink];
            else define(s, i, d);
            return;
        case Op::sc: return call(s, i);
        default: return other(s, i);
    }
}

}  // namespace nue::legacy::ppc::tool::analysis
