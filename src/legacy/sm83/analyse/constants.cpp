// Values, and what is left of them where two ways meet. One instruction: constants_step.cpp.
#include "analyse/constants.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {

uint32_t mixed(uint32_t a, uint32_t b) {
    uint32_t h = (a ^ 0x9E3779B9u) * 0x85EBCA6Bu;
    h ^= h >> 13;
    h = (h ^ b) * 0xC2B2AE35u;
    h ^= h >> 16;
    return kMixed | (h & 0x3FFFFFFFu);
}

static uint32_t hash(const Expression& e) { return mixed(uint32_t(e.base) << 24 | uint32_t(e.scale) << 16 | e.offset, e.index); }
uint32_t hash(const Value& v) { return mixed(hash(v.e), uint32_t(v.kind) << 16 | uint16_t(v.bank)); }

Value number(unsigned n) {
    Value v;
    v.e.offset = uint16_t(n & 0xFF);
    return v;
}

Value some(uint32_t index) {
    Value v;
    v.e.scale = 1;
    v.e.index = index;
    return v;
}

Value half(const Expression& e, bool high) {
    if (e.number()) return number(high ? e.offset >> 8 : e.offset);
    Value v;
    v.kind = high ? Value::Kind::high : Value::Kind::low;
    v.e = e;
    if (!high && e.base == Base::none) v.e.offset &= 0xFF;         // that is all that a low half says; word() takes the rest from the high one
    return v;
}

uint32_t index_of(const Value& v) {
    const bool half = v.kind == Value::Kind::low || v.kind == Value::Kind::high;
    if (v.kind == Value::Kind::low && v.e.base == Base::none && v.e.scale == 1 && v.e.offset == 0) return v.e.index;
    if (half && v.e.base >= Base::bc && v.e.offset == 0 && v.e.scale == 0) return (unsigned(v.e.base) - unsigned(Base::bc)) * 2 + (v.kind == Value::Kind::high ? 1 : 2);          // the register itself
    return hash(v);
}

Expression word(const Value& high, const Value& low) {
    Expression e;
    if (high.number() && low.number()) {
        e.offset = uint16_t(high.n() << 8 | low.n());
        return e;
    }
    if (high.kind == Value::Kind::high && low.kind == Value::Kind::low && high.e.base == low.e.base) {
        // Two halves of one address. When only the low one has the index, the program adds the carry on another way or not at all.
        const bool same = high.e.scale == low.e.scale && high.e.index == low.e.index;
        if (same || high.e.scale == 0) {
            e = low.e;
            if (e.base == Base::none) e.offset = uint16_t((high.e.offset & 0xFF00) | (low.e.offset & 0xFF));
            return e;
        }
    }
    e.scale = 1;
    if (high.number()) {                                           // something in a page that is known
        e.offset = uint16_t(high.n() << 8);
        if (low.kind == Value::Kind::low && low.e.base == Base::none) {
            e.offset = uint16_t(e.offset | (low.e.offset & 0xFF));
            e.scale = low.e.scale;
            e.index = low.e.index;
        } else e.index = index_of(low);
        return e;
    }
    e.index = mixed(index_of(high), index_of(low));
    return e;
}

Expression sum(const Expression& a, const Expression& b) {
    Expression e;
    if (a.base != Base::none && b.base != Base::none) {            // two addresses: no address
        e.scale = 1;
        e.index = mixed(hash(a), hash(b));
        return e;
    }
    e.base = a.base != Base::none ? a.base : b.base;
    e.offset = uint16_t(a.offset + b.offset);
    if (a.scale == 0 || b.scale == 0) {
        const Expression& with = a.scale ? a : b;
        e.scale = with.scale;
        e.index = with.index;
    } else if (a.index == b.index && a.scale + b.scale <= 128) {
        e.scale = uint8_t(a.scale + b.scale);
        e.index = a.index;
    } else {
        e.scale = 1;
        e.index = mixed(mixed(a.index, a.scale), mixed(b.index, b.scale));
    }
    return e;
}

Expression doubled(const Expression& e) {
    Expression d;
    if (e.number()) {
        d.offset = uint16_t(e.offset * 2);
        return d;
    }
    d.scale = 1;
    if (e.base != Base::none || e.scale > 64) {
        d.index = mixed(hash(e), 2);
        return d;
    }
    d.scale = uint8_t(e.scale * 2);
    d.index = e.index;
    // A number that was added to an index before it became one of an entry only says where counting begins (DEC A; ADD A,A): that is another index. An address that is doubled is half of a table's (LD H,20; ADD HL,HL).
    if (e.offset && e.offset < 0x100) {
        d.scale = 2;
        d.index = hash(e);
    } else d.offset = uint16_t(e.offset * 2);
    return d;
}

// ---- the machine

// Work memory, the cartridge's, high memory, and the two registers with the interrupts that wait and those that are wanted.
static bool is_cell(uint16_t address) { return (address >= 0xA000 && address < 0xE000) || address >= 0xFF80 || address == 0xFF0F; }

const Value* State::cell(uint16_t address) const {
    for (const Cell& c : cells) if (c.address == address) return &c.value;
    return nullptr;
}

void State::store(uint16_t address, const Value& value) {
    if (!is_cell(address)) return;
    for (Cell& c : cells) if (c.address == address) { c.value = value; return; }
    if (cells.size() == kCells) {
        cells.erase(cells.begin());
        forgot = symbolic;                                         // otherwise the one that goes would count as untouched
    }
    cells.push_back({address, value});
}

void State::push(const Slot& slot) {
    if (odd) {
        stack.clear();
        odd = false;
        lost = true;
    }
    if (stack.size() == kSlots) {
        stack.erase(stack.begin());
        lost = true;
    }
    stack.push_back(slot);
}

Slot State::pop(uint32_t unknown) {
    if (odd) {
        stack.clear();
        odd = false;
        lost = true;
    }
    if (stack.empty()) return {some(unknown), some(unknown + 1), false};
    const Slot top = stack.back();
    stack.pop_back();
    return top;
}

uint64_t hash(const State& x) {
    uint64_t h = 0xCBF29CE484222325ull;
    const auto put = [&](uint64_t v) { h = (h ^ v) * 0x100000001B3ull; h ^= h >> 29; };
    const auto value = [&](const Value& v) {
        put(uint64_t(v.kind) << 48 | uint64_t(uint16_t(v.bank)) << 32 | uint64_t(v.e.offset) << 16 | uint64_t(v.e.scale) << 8 | uint64_t(v.e.base));
        put(v.e.index);
    };
    for (const Value& v : x.r) value(v);
    for (const Value& v : x.mapper) value(v);
    for (uint16_t b : x.several) put(0x10000u + b);
    for (const Cell& c : x.cells) { put(0x20000u + c.address); value(c.value); }
    for (const Slot& s : x.stack) { put(0x40000u + s.called); value(s.high); value(s.low); }
    put(uint64_t(uint8_t(x.carry)) << 16 | uint64_t(uint8_t(x.ime)) << 8 | unsigned(x.odd) << 3 | unsigned(x.lost) << 2 | unsigned(x.symbolic) << 1 | unsigned(x.forgot));
    return h;
}

Registers registers(const State& x) {
    const auto n = [&](Register which) { const Value& v = x.mapper[size_t(which)]; return v.number() ? int(v.n()) : -1; };
    return {n(Register::low), n(Register::high), n(Register::mode)};
}

int shown_bank(const RomView& rom, const State& x, unsigned window) {
    const int bank = rom.shown(window, registers(x));
    return bank < 0 && window == 1 && x.several.size() == 1 ? int(x.several[0]) : bank;
}

std::vector<uint16_t> shown_banks(const RomView& rom, const State& x) {
    const int bank = rom.shown(1, registers(x));
    return bank >= 0 ? std::vector<uint16_t>{uint16_t(bank)} : x.several;
}

void show(const RomView& rom, State& x, const Location& at) {
    const auto set = [&](Register which, int n) {
        x.mapper[size_t(which)] = n >= 0 ? number(unsigned(n)) : some(joined_at(at) | (kMapperSlot + unsigned(which)));
    };
    if (at.window == 1) {
        if (shown_bank(rom, x, 1) == at.bank) return;
        const Registers r = rom.showing(at.bank);
        set(Register::low, r.low);
        set(Register::high, r.high);
        x.several.clear();
        if (shown_bank(rom, x, 1) != at.bank) set(Register::low, -1);          // no register shows it there: somebody said so
    } else if (at.bank != 0 && shown_bank(rom, x, 0) != at.bank) {
        set(Register::high, rom.showing(at.bank).high);
        set(Register::mode, 1);
        set(Register::low, -1);
        x.several.clear();
    }
}

// ---- meeting

static Value joined(const Value& a, const Value& b, uint32_t where, unsigned slot) {
    if (a == b) return a;
    const bool halves = a.kind == b.kind && (a.kind == Value::Kind::low || a.kind == Value::Kind::high);
    if (halves && a.e.base != Base::none && a.e.base == b.e.base) {                  // a loop that moves an address along: the same one, and how far nobody knows
        Value v = a;
        v.e = {0, 1, a.e.base, where | (8u + unsigned(a.e.base))};
        return v;
    }
    return some(where | slot);
}

static Value later(uint16_t address) {
    Value v;
    v.kind = Value::Kind::loaded;
    v.bank = 1;
    v.e.offset = address;
    return v;
}

void join(State& into, const State& other, uint32_t where, const RomView& rom) {
    for (unsigned n = 0; n < into.r.size(); ++n) into.r[n] = joined(into.r[n], other.r[n], where, n);

    if (into.mapper != other.mapper || into.several != other.several) {
        std::vector<uint16_t> banks = shown_banks(rom, into);
        const std::vector<uint16_t> more = shown_banks(rom, other);
        for (unsigned n = 0; n < into.mapper.size(); ++n) into.mapper[n] = joined(into.mapper[n], other.mapper[n], where, kMapperSlot + n);
        into.several.clear();
        if (!banks.empty() && !more.empty() && rom.shown(1, registers(into)) < 0) {
            banks.insert(banks.end(), more.begin(), more.end());
            std::sort(banks.begin(), banks.end());
            banks.erase(std::unique(banks.begin(), banks.end()), banks.end());
            if (banks.size() <= kSeveral) into.several = std::move(banks);
        }
    }

    if (into.symbolic) {
        for (Cell& c : into.cells) {
            const Value* v = other.cell(c.address);
            if (!v || !(*v == c.value)) c.value = later(c.address);
        }
        for (const Cell& c : other.cells) if (!into.cell(c.address)) into.store(c.address, later(c.address));
        into.forgot = into.forgot || other.forgot;
    } else {
        std::erase_if(into.cells, [&](const Cell& c) { const Value* v = other.cell(c.address); return !v || !(*v == c.value); });
    }

    into.lost = into.lost || other.lost || into.stack.size() != other.stack.size() || into.odd != other.odd;
    if (into.odd != other.odd) {
        into.stack.clear();
        into.odd = false;
    }
    const size_t depth = std::min(into.stack.size(), other.stack.size());
    into.stack.erase(into.stack.begin(), into.stack.end() - std::ptrdiff_t(depth));
    for (size_t n = 0; n < depth; ++n) {                           // from the top: that is what the next POP takes
        Slot& a = into.stack[depth - 1 - n];
        const Slot& b = other.stack[other.stack.size() - 1 - n];
        a.high = joined(a.high, b.high, where, kStackSlot + 2 * unsigned(n));
        a.low = joined(a.low, b.low, where, kStackSlot + 2 * unsigned(n) + 1);
        a.called = a.called && b.called;
    }
    if (into.carry != other.carry) into.carry = -1;
    if (into.ime != other.ime) into.ime = -1;
}

void refine(State& x, const Value value, uint8_t n) {
    if (value.number()) return;
    const auto look = [&](Value& v) { if (v == value) v = number(n); };
    for (Value& v : x.r) look(v);
    for (Cell& c : x.cells) look(c.value);
    for (Slot& s : x.stack) { look(s.high); look(s.low); }
    for (Value& v : x.mapper) {
        if (!(v == value)) continue;
        v = number(n);
        x.several.clear();
    }
}

void decide(State& equal, State& other, const Value value, uint8_t n, uint32_t id) {
    if (!value.number()) refine(equal, value, n);
    else clobber(value.n() == n ? other : equal, id);
}

void clobber(State& x, uint32_t id) {
    for (unsigned n = 0; n < x.r.size(); ++n) x.r[n] = some(id | n);
    x.cells.clear();
    x.forgot = x.symbolic;
    x.carry = -1;
    x.ime = -1;
}

}  // namespace nue::legacy::sm83::recomp
