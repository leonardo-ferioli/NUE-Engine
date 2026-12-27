// What the recognisers of jump tables share: the steps of an index, and reading the entries. The rules (a table ends before the first target behind it, what an entry has to lead to, how far a table without a bound is
// followed) are the ones of saturn-recomp and saturnkit, recomp/discover.py. Notice in ../licenses/, commits in README.md.
#include "analyse/tables.hpp"

#include <algorithm>
#include <cstdlib>

namespace nue::legacy::sh::recomp::discovery {

static constexpr size_t kMostEntries = 1024;

Steps steps_of(const TableContext& c, Value v, uint32_t least) {
    Steps out;
    out.first = v.offset;
    out.step = std::max(int32_t(v.scale) > 0 ? v.scale : 0u, least);
    for (unsigned depth = 0; depth < 4 && !v.known(); ++depth) {
        if (const State::Limit* l = c.state.limit_of(v.symbol)) {
            // j = scale * symbol + offset is what was compared: 0, scale, 2 * scale ... most. The value moves by `each` for every 1 of j.
            const int32_t scale = int32_t(l->scale), all = int32_t(v.scale);
            if (scale <= 0 || all % scale || l->offset % uint32_t(scale)) return out;
            const int32_t each = all / scale;
            uint64_t j = uint32_t(scale);
            const uint64_t apart = uint64_t(std::llabs(each));
            while (j * apart < least) j *= 2;                    // the compared number counts bytes, or halfwords
            if (l->most / j + 1 > kMostEntries) return out;
            const uint32_t first = v.offset - uint32_t(each) * l->offset;
            for (uint64_t at = 0; at <= l->most; at += j) out.values.push_back(first + uint32_t(each) * uint32_t(at));
            out.first = first;
            out.step = uint32_t(j) * uint32_t(each);
            out.bounded = true;
            return out;
        }
        const Symbol& y = c.constants.symbol(v.symbol);
        if (y.kind == Symbol::masked) {
            const uint32_t mask = y.mask;
            for (uint32_t bits = 0;; bits = (bits - mask) & mask) {                     // every number that has only bits of the mask, upwards
                const uint32_t moved = bits * v.scale;
                if (least < 2 || moved % least == 0) out.values.push_back(v.offset + moved);
                if (out.values.size() > kMostEntries || bits > 0xFFFF) { out.values.clear(); return out; }
                if (bits == mask) break;
            }
            if (out.values.size() > 1) out.step = out.values[1] - out.values[0];
            out.bounded = true;
            return out;
        }
        if (y.kind != Symbol::widened) return out;
        // The low bits of another number: the same number, if a comparison says that it is small enough.
        const Value from = y.from;
        const State::Limit* l = from.known() ? nullptr : c.state.limit_of(from.symbol);
        if (!l || l->scale != from.scale || l->offset != from.offset || l->most > (1u << (y.is_signed ? y.bits - 1 : y.bits)) - 1) return out;
        v = {from.symbol, from.scale * v.scale, from.offset * v.scale + v.offset};
    }
    return out;
}

bool leads_to_code(const TableContext& c, uint32_t a) {
    if (!c.map.inside(a) || (c.walk.literals.count(a) && !c.walk.starts.count(a))) return false;
    return c.walk.starts.count(a) || reads_like_code(c.map, a);
}

bool read_entries(const TableContext& c, const Shape& s, const Rules& rules, FoundTable* out) {
    if (!s.reads) return false;
    const uint32_t bytes = s.bits / 8;
    if (!s.steps.bounded && (!s.steps.step || s.steps.step % bytes)) return false;
    FoundTable t;
    bool first = true, seen_view = false;
    uint32_t begin = 0, end = 0, nearest = 0xFFFFFFFFu;          // nearest: the first target behind the beginning
    for (size_t k = 0; k < (s.steps.bounded ? s.steps.values.size() : kMostEntries); ++k) {
        const uint32_t place = c.map.fold(s.steps.bounded ? s.steps.values[k] : s.steps.first + uint32_t(k) * s.steps.step);
        if (!first && uint64_t(place) + bytes > nearest) break;
        // Code that is known already is no table, unless the program reads it as one (`both`).
        const bool readable = place % bytes == 0 && c.map.holds(place, bytes) && !(c.map.role(place) & (kCode | kNotCode)) && !c.walk.starts.count(place & ~1u) && !c.walk.slots.count(place & ~1u);
        if (!readable) { if (s.steps.bounded) return false; break; }
        uint32_t entry = bytes == 1 ? c.map.byte(place) : bytes == 2 ? c.map.half(place) : c.map.word(place);
        if (s.is_signed && s.bits < 32 && entry >> (s.bits - 1)) entry |= 0xFFFFFFFFu << s.bits;
        const uint32_t raw = s.base + s.factor * entry, target = c.map.fold(raw);
        const uint32_t away = target > s.jump ? target - s.jump : s.jump - target;
        const uint32_t start = first ? place : begin;
        bool good = leads_to_code(c, target) && !(rules.within && away > rules.within) && !(rules.ahead && target <= place);
        if (seen_view && raw - target != t.view) good = false;                           // two views of the memory in one table: nobody does that
        if (good && target >= start && target < place + bytes) good = false;            // into what was read as the table already
        if (!good) { if (s.steps.bounded) return false; break; }
        t.view = raw - target;
        seen_view = true;
        if (first) begin = place;
        begin = std::min(begin, place);
        end = std::max(end, place + bytes);
        first = false;
        if (target >= end) nearest = std::min(nearest, target);
        if (std::find(t.targets.begin(), t.targets.end(), target) == t.targets.end()) t.targets.push_back(target);
        t.reads.push_back({place, bytes});
    }
    if (t.reads.size() < rules.least || t.reads.empty()) return false;
    // A record is its entry and what follows it up to the next one.
    const uint32_t step = s.steps.step;
    if (int32_t(step) > int32_t(bytes) && nearest - end >= step - bytes && c.map.holds(end, step - bytes) && step <= 256) end += step - bytes;
    t.table = begin;
    t.spans.push_back({begin, end - begin});
    *out = std::move(t);
    return true;
}

bool find_table(const TableContext& c, const Instruction& i, Value target, FoundTable* out) {
    if (target.known() || target.symbol == Constants::kLost) return false;
    const Symbol& y = c.constants.symbol(target.symbol);
    if (y.kind == Symbol::choice) {                              // two ways through the function, each with its own number
        FoundTable t;
        bool first = true;
        for (uint32_t n : y.numbers) {
            const uint32_t raw = target.offset + target.scale * n, to = c.map.fold(raw);
            if (!leads_to_code(c, to) || (!first && raw - to != t.view)) return false;
            t.view = raw - to;
            first = false;
            t.targets.push_back(to);
        }
        *out = std::move(t);
        return !out->targets.empty();
    }
    Shape s;
    s.jump = i.address;
    s.relative = i.op == Op::braf || i.op == Op::bsrf;
    if (y.kind == Symbol::load) {
        if (y.from.known() || y.from.symbol == Constants::kLost) return false;           // a pointer in a variable, or an address that nobody can follow
        s.reads = true;
        s.base = target.offset;
        s.factor = target.scale;
        s.bits = y.bits;
        s.is_signed = y.is_signed;
        s.steps = steps_of(c, y.from, y.bits / 8);
    } else {
        s.steps = steps_of(c, target, 2);
    }
    return hitachi_table(c, s, out) || gcc_table(c, s, out) || asm_table(c, s, out);
}

}  // namespace nue::legacy::sh::recomp::discovery
