#include "analyse/tables.hpp"
#include "analyse/walk.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {

std::vector<Shape> Tables::shapes(const Value& high, const Value& low, const Value& bank, const State& x, const Location& jump) const {
    const Expression &h = high.e, &l = low.e;
    if (high.kind != Value::Kind::loaded || low.kind != Value::Kind::loaded || high.bank != low.bank) return {};
    if (h.base != Base::none || l.base != Base::none || l.scale == 0 || h.scale != l.scale || h.index != l.index || h.offset == l.offset) return {};
    const bool with_bank = bank.kind == Value::Kind::loaded && bank.bank == low.bank && bank.e.base == Base::none && bank.e.scale == l.scale && bank.e.index == l.index;
    unsigned first = std::min(h.offset, l.offset), last = std::max(h.offset, l.offset);
    if (with_bank) {
        first = std::min(first, unsigned(bank.e.offset));
        last = std::max(last, unsigned(bank.e.offset));
    }
    // An address that nobody knows plus a small number is a field of a record in memory.
    if (!sensible(first) || (l.scale == 1 && first < 0x0150)) return {};

    Shape s;
    const unsigned span = last - first + 1;
    // Not counted: multiplied where nobody saw it, and then the entry is as large as what is read of it. Or halves that are not side by side: there is a table for each.
    const bool side_by_side = h.offset == l.offset + 1 || l.offset == h.offset + 1;
    s.counted = l.scale >= 2;
    s.stride = s.counted ? l.scale : side_by_side && span <= 4 ? span : 1;
    s.low = l.offset - first;
    s.high = h.offset - first;
    if (with_bank) s.bank = int(bank.e.offset - first);
    s.banks = jump.window == 1 ? std::vector<uint16_t>{jump.bank} : shown_banks(rom_, x);
    const unsigned window = first >> 14;
    std::vector<uint16_t> in;                                      // the bank that the table is in
    if (low.bank >= 0) in = {uint16_t(low.bank)};
    else if (window == 0) in = {0};
    else in = s.banks;
    std::vector<Shape> list;
    for (uint16_t b : in) {
        s.where = {uint8_t(window), b, uint16_t(first)};
        if (rom_.inside(s.where)) list.push_back(s);
    }
    return list;
}

void Tables::given(const Table& table) {
    Known t;
    t.shape.where = table.where;
    t.given = t.done = true;
    t.count = table.entries;
    t.target_bank = table.target_bank;
    tables_[table.where] = std::move(t);
}

bool Tables::add(Walk& walk, const Shape& shape, const Origin& origin) {
    const auto known = tables_.find(shape.where);
    if (known != tables_.end()) {
        Known& t = known->second;
        if (std::find(t.origins.begin(), t.origins.end(), origin) == t.origins.end()) t.origins.push_back(origin);
        if (t.given || !t.entries.empty()) walk.note(origin, true);
        return t.given || !t.done || !t.entries.empty();
    }
    Known t;
    t.shape = shape;
    if (const Node* n = graph_.find(origin.site); n && (n->instruction.flags & isa::kCall)) {
        t.shape.behind = shape.where == Location{origin.site.window, origin.site.bank, n->instruction.next()};
    }
    if (!shape.counted && !t.shape.behind && !graph_.points_at(shape.where)) return false;
    for (unsigned n = 0; n < std::max(shape.least, 1u); ++n) {
        std::vector<Location> to;
        if (!acceptable(walk, t.shape, n, &to)) return false;
    }
    t.origins.push_back(origin);
    tables_.emplace(shape.where, std::move(t));
    return true;
}

bool Tables::read(Walk& walk) {
    for (auto& [where, t] : tables_) {
        if (t.done) continue;
        if (entry(walk, t)) return true;
        t.done = true;
        if (t.entries.empty()) for (const Origin& o : t.origins) walk.open(o, "it reads its target from " + name(where) + ", and what is there is no table");
    }
    return false;
}

// An entry is none when its bytes are known for something else, or somebody loads the address where it would be (another object begins there), or it does not lead to code.
bool Tables::acceptable(const Walk& walk, const Shape& s, unsigned n, std::vector<Location>* to) const {
    const unsigned first = s.where.address + n * s.stride, apart = s.low > s.high ? s.low - s.high : s.high - s.low;
    if (n >= longest_ || (apart > s.stride && n * s.stride >= apart)) return false;                   // the table of the other halves begins
    const int places[3] = {int(s.low), int(s.high), s.bank};
    uint8_t bytes[3] = {};
    for (unsigned k = 0; k < 3; ++k) {
        if (places[k] < 0) continue;
        const unsigned address = first + unsigned(places[k]);
        if (address >> 14 != s.where.window) return false;
        const Location byte{s.where.window, s.where.bank, uint16_t(address)};
        if (graph_.covered(byte) || graph_.held(byte) != Held::nothing || (n && !s.behind && graph_.points_at(byte))) return false;
        bytes[k] = rom_.byte(byte);
    }
    const unsigned address = unsigned(bytes[1]) << 8 | bytes[0], window = address >> 14;
    if (!sensible(address)) return false;
    std::vector<uint16_t> banks;
    if (window == 0) banks = {uint16_t(s.where.window == 0 ? s.where.bank : 0)};
    else if (s.bank >= 0) {
        const int bank = rom_.shown(1, {bytes[2], 0, 0});
        if (bank >= 0) banks = {uint16_t(bank)};
    } else if (!s.banks.empty()) banks = s.banks;
    else if (s.where.window == 1) banks = {s.where.bank};
    for (uint16_t b : banks) {
        const Location target{uint8_t(window), b, uint16_t(address)};
        const bool itself = window == s.where.window && b == s.where.bank && address >= s.where.address && address < first + s.stride;
        if (!itself && walk.plausible(target)) to->push_back(target);
    }
    return !to->empty();
}

bool Tables::entry(Walk& walk, Known& t) {
    const unsigned n = unsigned(t.entries.size());
    std::vector<Location> to;
    if (!acceptable(walk, t.shape, n, &to)) return false;
    hold(t, n, Held::table);
    Entry e;
    for (const Location& l : to) if (walk.go(t.origins.front().site, l, Found::table, Strength::guess, walk.nothing_known(l), false)) e.to.push_back(l);
    if (e.to.empty()) {
        hold(t, n, Held::nothing);
        return false;
    }
    t.entries.push_back(std::move(e));
    if (n == 0) for (const Origin& o : t.origins) walk.note(o, true);
    return true;
}

void Tables::hold(const Known& t, unsigned n, Held what) {
    const Shape& s = t.shape;
    for (const int place : {int(s.low), int(s.high), s.bank}) {
        if (place >= 0) graph_.hold({s.where.window, s.where.bank, uint16_t(s.where.address + n * s.stride + unsigned(place))}, 1, what);
    }
}

void Tables::cut(Known& t, unsigned n) {
    for (unsigned k = n; k < t.entries.size(); ++k) {
        hold(t, k, Held::nothing);
        for (const Location& to : t.entries[k].to) {
            bool also = false;
            for (unsigned j = 0; j < n; ++j) also = also || std::find(t.entries[j].to.begin(), t.entries[j].to.end(), to) != t.entries[j].to.end();
            if (!also) graph_.unlink(t.origins.front().site, to);
        }
    }
    t.entries.resize(n);
    t.done = true;
}

void Tables::end_before(const Location& code) {
    for (auto& [where, t] : tables_) {
        if (t.given || where.window != code.window || where.bank != code.bank) continue;
        for (unsigned n = 0; n < t.entries.size(); ++n) {
            const unsigned first = where.address + n * t.shape.stride;
            if (code.address != first + t.shape.low && code.address != first + t.shape.high && (t.shape.bank < 0 || code.address != first + unsigned(t.shape.bank))) continue;
            cut(t, n);
            return;
        }
    }
}

void Tables::sweep(Walk& walk) {
    for (auto i = tables_.begin(); i != tables_.end();) {
        Known& t = i->second;
        if (t.given) { ++i; continue; }
        const bool held = graph_.decoded(t.origins.front().site);
        std::erase_if(t.origins, [&](const Origin& o) { return !graph_.decoded(o.site); });
        if (!held) {                                               // the edges went with the first origin: the next one gets them, and the table is read again
            for (unsigned n = 0; n < t.entries.size(); ++n) hold(t, n, Held::nothing);
            t.entries.clear();
            t.done = false;
        }
        if (t.origins.empty()) { i = tables_.erase(i); continue; }
        for (unsigned n = 0; n < t.entries.size(); ++n) {
            std::erase_if(t.entries[n].to, [&](const Location& to) { return !graph_.find(to); });
            if (!t.entries[n].to.empty()) continue;
            cut(t, n);                                             // it led to something that is no code: the table was at its end before
            if (n == 0) for (const Origin& o : t.origins) walk.open(o, "it reads its target from " + name(i->first) + ", and what is there leads to no code");
            break;
        }
        ++i;
    }
}

// ---- rows of JP n16
bool Tables::is_jump(unsigned window, uint16_t bank, int address) const {
    if (address < 0 || unsigned(address) >> 14 != window || unsigned(address + 2) >> 14 != window) return false;
    const Location where{uint8_t(window), bank, uint16_t(address)};
    if (graph_.held(where) != Held::nothing || (graph_.covered(where) && !graph_.decoded(where))) return false;
    const isa::Instruction i = rom_.decode(where);
    return i.opcode == 0xC3 && sensible(i.operand);
}

void Tables::row(Walk& walk, const Location& jump) {
    int before = 0, behind = 0;
    while (before < int(longest_) && is_jump(jump.window, jump.bank, jump.address - 3 * (before + 1))) ++before;
    while (behind < int(longest_) && is_jump(jump.window, jump.bank, jump.address + 3 * (behind + 1))) ++behind;
    if (before + behind < 2) return;
    for (const int by : {-3, 3}) {
        if (by < 0 ? before == 0 : behind == 0) continue;
        const Location next{jump.window, jump.bank, uint16_t(jump.address + by)};
        walk.go(jump, next, Found::table, Strength::guess, walk.nothing_known(next), false);            // which looks at its own neighbours
    }
}

std::vector<uint16_t> Tables::interfaces(uint16_t address) {
    std::vector<uint16_t> list;
    if (address >> 14 != 1 || (address - 0x4000) % 3) return list;
    for (unsigned b = 1; b < rom_.banks(); ++b) {
        const auto [i, added] = rows_.try_emplace(uint16_t(b), 0u);
        if (added) while (i->second < longest_ && is_jump(1, uint16_t(b), int(0x4000 + 3 * i->second))) ++i->second;
        if (i->second >= 3 && address < 0x4000 + 3 * i->second) list.push_back(uint16_t(b));
    }
    return list;
}

std::vector<TableFound> Tables::found() const {
    std::vector<TableFound> list;
    for (const auto& [where, t] : tables_) {
        TableFound f{where, t.given ? t.count : unsigned(t.entries.size())};
        if (!f.entries) continue;
        f.target_bank = t.target_bank;
        if (!t.given) {
            f.plain = t.shape.stride == 2 && t.shape.low == 0 && t.shape.high == 1 && t.shape.bank < 0;
            std::set<uint16_t> banks;
            for (const Entry& e : t.entries) for (const Location& to : e.to) if (to.window == 1) banks.insert(to.bank);
            if (banks.size() > 1) f.plain = false;
            if (banks.size() == 1 && !(where.window == 1 && where.bank == *banks.begin())) f.target_bank = *banks.begin();
        }
        list.push_back(f);
    }
    return list;
}

}  // namespace nue::legacy::sm83::recomp
