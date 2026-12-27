// One instruction on values of which only some are known. Decoded by the fields of the opcode, as in runtime/interpreter.cpp: x = bits 7-6, y = 5-3, z = 2-0, p = 5-4, q = 3.
//
// Exact on numbers. On an address with an index in it, the shapes that programs use to choose an entry of a table are followed: sums of 16 bits, sums of two bytes with ADC, a sum on the low byte with the carry
// added on a way of its own (JR NC over INC H), doubling by ADD A,A, SLA and RL, RLCA, ADD HL,HL. Whatever else happens to an unknown gives a new unknown, which is the same one whenever the same is done to the same.
#include "analyse/constants.hpp"

namespace nue::legacy::sm83::recomp {
namespace {

Value derived(unsigned what, const Value& a, const Value& b) { return some(mixed(mixed(what, hash(a)), hash(b))); }

Expression address(unsigned n) {
    Expression e;
    e.offset = uint16_t(n);
    return e;
}

// A byte as a term of a sum.
Expression term(const Value& v) {
    if (v.kind == Value::Kind::low) return v.e;
    Expression e;
    e.scale = 1;
    e.index = index_of(v);
    return e;
}

Value added(const Value& a, const Value& b) { return half(sum(term(a), term(b)), false); }

// ADC, which programs use for the upper byte of an address. `wide`: the address that `v` is the upper half of, or v * 0100.
Value added_with_carry(const Value& a, const Value& v, const Expression& wide, unsigned carry) {
    if (a.number() && v.number()) return number(a.n() + v.n() + carry);
    if (v.number() && v.n() == 0) return a;                        // the carry of an index: the address keeps its index in the low half
    if (a.number() && a.n() == 0) return v;
    const bool first = a.kind == Value::Kind::high, second = v.kind == Value::Kind::high;
    if (first && v.number()) return half(sum(a.e, wide), true);
    if (a.number() && second) return half(sum(address(a.n() << 8u), v.e), true);
    if (first && second) return half(sum(a.e, v.e), true);
    return derived(1, a, v);
}

Value shifted_left(const Value& v, unsigned carry) {
    if (v.number()) return number(v.n() * 2u + carry);
    if (v.kind == Value::Kind::high) return half(doubled(v.e), true);
    return half(doubled(term(v)), false);
}

// RLC RRC RL RR SLA SRA SWAP SRL.
Value rotated(unsigned y, const Value& v, int8_t& carry) {
    const int before = carry;
    if (v.number()) {
        const unsigned n = v.n(), in = before > 0 ? 1 : 0;
        carry = y == 6 ? int8_t(0) : int8_t(y == 0 || y == 2 || y == 4 ? n >> 7 : n & 1);
        switch (y) {
            case 0: return number(n << 1 | n >> 7);
            case 1: return number(n >> 1 | n << 7);
            case 2: return number(n << 1 | in);
            case 3: return before < 0 ? derived(0x103, v, v) : number(n >> 1 | in << 7);
            case 4: return number(n << 1);
            case 5: return number(n >> 1 | (n & 0x80));
            case 6: return number(n << 4 | n >> 4);
            default: return number(n >> 1);
        }
    }
    carry = y == 6 ? 0 : -1;
    if (y == 0 || y == 2 || y == 4) return shifted_left(v, 0);     // times two, as long as nothing falls off at the top
    return derived(0x100 + y, v, v);
}

// ADD ADC SUB SBC AND XOR OR CP. `self`: the operand is A.
void alu(State& x, unsigned y, const Value& v, const Expression& wide, bool self) {
    Value& a = x.r[reg::a];
    const bool numbers = a.number() && v.number(), same = self || a == v;
    const unsigned m = a.n(), n = v.n(), in = x.carry > 0 ? 1 : 0;
    const Value old = a;
    switch (y) {
        case 0:
            a = numbers ? number(m + n) : self ? shifted_left(old, 0) : added(old, v);
            x.carry = numbers ? int8_t(m + n > 0xFF) : int8_t(-1);
            return;
        case 1:
            a = added_with_carry(old, v, wide, in);
            x.carry = numbers && x.carry >= 0 ? int8_t(m + n + in > 0xFF) : int8_t(-1);
            return;
        case 2:
            if (same) a = number(0);
            else if (v.number()) a = half(sum(term(old), address(0x10000u - n)), false);
            else a = derived(2, old, v);
            x.carry = same ? int8_t(0) : numbers ? int8_t(m < n) : int8_t(-1);
            return;
        case 3:
            if (numbers && x.carry >= 0) {
                a = number(m - n - in);
                x.carry = int8_t(m < n + in);
            } else {
                a = derived(3, old, v);
                x.carry = -1;
            }
            return;
        case 4: a = numbers ? number(m & n) : same ? old : v.number() && n == 0 ? number(0) : derived(4, old, v); break;
        case 5: a = same ? number(0) : numbers ? number(m ^ n) : derived(5, old, v); break;
        case 6: a = numbers ? number(m | n) : same || (v.number() && n == 0) ? old : derived(6, old, v); break;
        default: x.carry = same ? int8_t(0) : numbers ? int8_t(m < n) : int8_t(-1); return;             // CP
    }
    x.carry = 0;
}

// Whether adding an index to this lower half can have left a carry for the upper one.
bool carries(const Value& low) { return low.kind == Value::Kind::low && low.e.scale != 0 && (low.e.base != Base::none || low.e.offset != 0); }

// INC r, DEC r.
void count(State& x, unsigned y, int by) {
    Value& v = x.r[y];
    if (y < 6 && !(y & 1)) {                                       // B, D, H
        const bool carry = by > 0 && carries(x.r[y + 1]);          // INC H behind JR NC: the address is the same one, with its index
        if (carry && (v.number() || (v.kind == Value::Kind::high && v.e.scale == 0))) return;
        if (v.kind == Value::Kind::high) {
            v = half(sum(v.e, address(by > 0 ? 0x0100 : 0xFF00)), true);
            return;
        }
    }
    v = v.number() ? number(unsigned(v.n() + by)) : half(sum(term(v), address(by > 0 ? 1 : 0xFFFF)), false);
}

// SP moves by bytes, without anything being read or written.
void move_stack(State& x, int by) {
    for (; by > 0; --by) {
        if (x.odd && !x.stack.empty()) x.stack.pop_back();
        x.odd = !x.odd;
    }
    for (; by < 0; ++by) {
        if (!x.odd) x.push({some(kFresh), some(kFresh), false});   // whatever was left there
        x.odd = !x.odd;
    }
}

struct Machine {
    const Sight& s;
    State& x;
    const isa::Instruction& i;
    Write* out;

    Value fresh(unsigned slot) const { return some(s.fresh | slot); }
    Expression hl() const { return x.pair(reg::h); }

    void store(const Expression& e, const Value& v) {
        out->there = true;
        out->value = v;
        if (e.number()) {
            out->known = true;
            out->address = e.offset;
            if (e.offset >= 0x8000) x.store(e.offset, v);
        } else if (e.base == Base::none && e.scale == 1 && e.offset >= 0x2000 && e.offset < 0x8000 && !(e.offset & 0xFF)) {
            out->known = true;                                     // LD H,20; LD (HL),A: the mapper does not look at L
            out->address = e.offset;
        } else if (e.base == Base::none && e.offset >= 0x8000) {   // somewhere in a list
            std::erase_if(x.cells, [&](const Cell& c) { return c.address >= e.offset && c.address - e.offset < 0x100; });
            x.forgot = x.symbolic;
        }
    }

    void bits() {                                                  // the opcodes behind CB
        const unsigned op = i.opcode & 0xFFu, y = op >> 3 & 7, z = op & 7;
        if (op >> 6 == 1) return;                                  // BIT
        const Value v = z == 6 ? load(s, x, hl()) : x.r[z];
        Value to;
        if (op >> 6 == 0) to = rotated(y, v, x.carry);
        else if (v.number()) to = number(op >> 6 == 2 ? v.n() & ~(1u << y) : v.n() | 1u << y);
        else to = derived(0x180 + (op >> 3), v, v);
        if (z == 6) store(hl(), to);
        else x.r[z] = to;
    }

    void low() {                                                   // 00 to 3F
        const unsigned op = i.opcode, y = op >> 3 & 7, z = op & 7, p = op >> 4 & 3, q = op >> 3 & 1;
        Value& a = x.r[reg::a];
        switch (z) {
            case 0:
                if (y == 1) {                                      // LD (n16),SP
                    store(address(i.operand + 1u), fresh(1));
                    store(address(i.operand), fresh(0));
                }
                return;
            case 1:
                if (!q) {
                    if (p < 3) x.set_pair(p * 2, address(i.operand));
                    else moved_away();
                } else {
                    x.set_pair(reg::h, p == 3 ? unknown_word() : p == 2 ? doubled(hl()) : sum(hl(), x.pair(p * 2)));
                    x.carry = -1;
                }
                return;
            case 2: {
                const Expression at = p == 0 ? x.pair(reg::b) : p == 1 ? x.pair(reg::d) : hl();
                if (q) a = load(s, x, at);
                else store(at, a);
                if (p >= 2) x.set_pair(reg::h, sum(at, address(p == 2 ? 1 : 0xFFFF)));
                return;
            }
            case 3:
                if (p == 3) move_stack(x, q ? -1 : 1);
                else x.set_pair(p * 2, sum(x.pair(p * 2), address(q ? 0xFFFF : 1)));
                return;
            case 4: case 5:
                if (y != 6) return count(x, y, z == 4 ? 1 : -1);
                store(hl(), changed(load(s, x, hl()), z == 4 ? 1 : 0xFFFF));
                return;
            case 6:
                if (y == 6) store(hl(), number(i.operand));
                else x.r[y] = number(i.operand);
                return;
            default: break;
        }
        switch (y) {
            case 0: case 1: case 2: case 3: a = rotated(y, a, x.carry); return;      // RLCA RRCA RLA RRA
            case 4: a = derived(0x200, a, a); x.carry = -1; return;                  // DAA
            case 5: a = a.number() ? number(~unsigned(a.n())) : derived(0x201, a, a); return;
            case 6: x.carry = 1; return;
            default: x.carry = x.carry < 0 ? int8_t(-1) : int8_t(!x.carry); return;
        }
    }

    void high() {                                                  // C0 to FF
        const unsigned op = i.opcode, y = op >> 3 & 7, z = op & 7, p = op >> 4 & 3, q = op >> 3 & 1;
        Value& a = x.r[reg::a];
        switch (z) {
            case 0:
                if (y == 4) store(address(0xFF00u | i.operand), a);
                else if (y == 5) { move_stack(x, int8_t(i.operand)); x.carry = -1; }
                else if (y == 6) a = load(s, x, address(0xFF00u | i.operand));
                else if (y == 7) { x.set_pair(reg::h, unknown_word()); x.carry = -1; }
                return;
            case 1:
                if (!q) {
                    const Slot top = x.pop(s.fresh | 2);
                    if (p == 3) { a = top.high; x.carry = -1; }
                    else { x.r[p * 2] = top.high; x.r[p * 2 + 1] = top.low; }
                } else if (p == 3) moved_away();                   // LD SP,HL
                return;
            case 2:
                if (y == 4) store(sum(address(0xFF00), term(x.r[reg::c])), a);
                else if (y == 5) store(address(i.operand), a);
                else if (y == 6) a = load(s, x, sum(address(0xFF00), term(x.r[reg::c])));
                else if (y == 7) a = load(s, x, address(i.operand));
                return;
            case 3:
                if (y >= 6) x.ime = y == 7;
                return;
            case 5:
                if (!q) x.push(p == 3 ? Slot{a, fresh(0), false} : Slot{x.r[p * 2], x.r[p * 2 + 1], false});
                return;
            case 6: {
                const Value n = number(i.operand);
                alu(x, y, n, address(n.n() << 8u), false);
                return;
            }
            default: return;
        }
    }

    Expression unknown_word() const {
        Expression e;
        e.scale = 1;
        e.index = s.fresh | 4;
        return e;
    }
    void moved_away() {
        x.stack.clear();
        x.odd = false;
        x.lost = true;
    }
    static Value changed(const Value& v, unsigned by) { return v.number() ? number(v.n() + by) : half(sum(term(v), address(by)), false); }
};

}  // namespace

Value load(const Sight& s, const State& x, const Expression& e) {
    const unsigned window = e.offset >> 14;
    if (e.number()) {
        if (window < 2) {
            const int bank = s.bank[window];
            if (bank >= 0 && unsigned(bank) < s.rom.banks()) return number(s.rom.byte({uint8_t(window), uint16_t(bank), e.offset}));
        } else if (const Value* v = x.cell(e.offset)) return *v;
    }
    Value v;
    v.kind = Value::Kind::loaded;
    v.e = e;
    if (e.base != Base::none) v.bank = kCallersBank;               // the window follows when the address is known
    else v.bank = window < 2 ? s.bank[window] : int16_t(x.forgot ? 1 : 0);
    return v;
}

void step(const Sight& s, State& x, const isa::Instruction& i, Write* out) {
    *out = {};
    Machine m{s, x, i, out};
    if (i.opcode & 0x100) return m.bits();
    const unsigned op = i.opcode, y = op >> 3 & 7, z = op & 7;
    if (op < 0x40) return m.low();
    if (op >= 0xC0) return m.high();
    if (op == 0x76) return;                                        // HALT
    const Value v = z == 6 ? load(s, x, m.hl()) : x.r[z];
    if (op < 0x80) {
        if (y == 6) m.store(m.hl(), v);
        else x.r[y] = v;
        return;
    }
    // The address that B, D or H is the upper half of, for ADC on the upper bytes.
    const Expression wide = z < 6 && !(z & 1) ? x.pair(z) : address(v.n() << 8u);
    alu(x, y, v, wide, z == reg::a);
}

}  // namespace nue::legacy::sm83::recomp
