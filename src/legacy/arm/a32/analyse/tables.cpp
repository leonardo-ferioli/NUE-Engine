#include "a32/analyse/tables.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
using Kind = Expr::Kind;
constexpr uint64_t kLongest = 4096;             // entries of a table whose length is known
constexpr uint32_t kGuessed = 1024;             // and of one whose length is not

void collect(Value v, std::vector<Value>& all) {
    if (!v || std::find(all.begin(), all.end(), v) != all.end()) return;
    all.push_back(v);
    collect(v->a, all);
    collect(v->b, all);
}
// Is everything in it constant once `index` is?
bool closes(Value v, Value index) {
    if (v == index || v->constant()) return true;
    if (v->kind == Kind::Leaf || v->kind == Kind::Choice) return false;
    return closes(v->a, index) && (!v->b || closes(v->b, index));
}

struct Reader {
    const Machine& m;
    const Instr& i;
    Value to, index;
    Isa isa;
    Table table;
    uint32_t end = kUnknown;                    // the first place of the program behind the table that the table itself names: no table goes past it
    uint32_t start = kUnknown;

    enum class Entry { Good, Hole, Over, Misaligned };
    Entry entry(uint32_t number) {
        Reads reads;
        const std::optional<uint32_t> address = m.evaluate(to, index, number, &reads);
        for (const auto& [at, bytes] : reads) if (at >= end) return Entry::Over;
        if (!address) return Entry::Misaligned;
        if (!reads.empty()) start = std::min(start, reads.begin()->first);
        const uint32_t key = key_of(i, isa, *address);
        // An offset of 0 names the table itself: a number without a case, in tables that people write.
        if (*address == start || !leads_to_code(m.image, key) || (!(key & 1) && (*address & 3))) return Entry::Hole;
        table.reads.insert(reads.begin(), reads.end());
        table.targets.push_back(key);
        if (const uint32_t place = key & ~1u; start != kUnknown && place > start) end = std::min(end, place);
        return Entry::Good;
    }
};

// add pc, pc, r3, lsl #n without a table: into a row of branches, into pairs or fours of instructions that each end in a branch, or into a loop that somebody unrolled.
// Where the row ends can be seen.
std::optional<Table> into_code(const Machine& m, const Instr& i) {
    if (i.thumb || i.op != Op::Add || i.rn != 15 || i.rm < 0 || i.rs >= 0 || i.shift != Shift::Lsl || i.amount < 2 || i.amount > 6) return std::nullopt;
    const uint32_t start = i.pc_read(), step = 1u << i.amount;
    const auto ends = [](const Instr& x) { return x.writes_pc() && x.cond == kAlways; };
    Table t;
    if (m.image.instruction(start).op == Op::B) {
        for (uint32_t pc = start; t.targets.size() < kGuessed; pc += step) {
            const Instr x = m.image.instruction(pc);
            if (x.op != Op::B || x.cond != kAlways) break;
            t.targets.push_back(pc);
        }
        return t.targets.empty() ? std::nullopt : std::optional<Table>(t);
    }
    if (i.cond != kAlways) return std::nullopt;                         // there is a comparison, and it was not understood
    // Steps that each end in a jump, for as long as they do.
    for (uint32_t at = start; t.targets.size() < kGuessed; at += step) {
        bool good = true;
        for (uint32_t pc = at; pc < at + step && good; pc += 4) {
            const Instr x = m.image.instruction(pc);
            good = x.op != Op::Undefined && ends(x) == (pc + 4 == at + step);
        }
        if (!good) break;
        t.targets.push_back(at);
    }
    if (!t.targets.empty()) return t;
    for (uint32_t pc = start; t.targets.size() < kGuessed; pc += 4) {   // unrolled: straight on to the first jump
        const Instr x = m.image.instruction(pc);
        if (x.op == Op::Undefined) return std::nullopt;
        if ((pc - start) % step == 0) t.targets.push_back(pc);
        if (ends(x)) return t;
    }
    return std::nullopt;
}
}  // namespace

uint32_t key_of(const Instr& i, Isa isa, uint32_t address) {
    if (i.op == Op::Bx || i.op == Op::Blx || ((i.loads() || i.op == Op::Ldm) && isa != Isa::V4T)) return address & 1 ? address : address & ~3u;
    return i.thumb ? address | 1 : address & ~3u;
}
bool leads_to_code(const Image& image, uint32_t key) { return image.code(key & ~1u) && image.instruction(key).op != Op::Undefined; }

std::optional<Table> find_table(const Machine& m, const State& s, const Instr& i, Value to) {
    const Isa isa = m.image.program().isa;
    if (!to) return std::nullopt;
    if (to->kind == Kind::Choice) {
        Table t;
        for (Value v = to; v; v = v->kind == Kind::Choice ? v->a : nullptr) t.targets.insert(t.targets.begin(), key_of(i, isa, (v->kind == Kind::Choice ? v->b : v)->number()));
        t.pointers = true;
        return t;
    }
    std::vector<Value> nodes;
    collect(to, nodes);
    Value index = nullptr, whole = nullptr;     // the value with the fewest numbers; the smallest one, whatever it can be
    Bounds range;
    bool loads = false, places = false;
    for (const Value v : nodes) {
        loads |= v->kind == Kind::Load;
        places |= v->constant() && m.image.code(v->number() & ~1u);
        if (v == to || v->constant() || !closes(to, v)) continue;
        const Bounds r = m.range(s, v);
        if (r.count() && (!index || r.count() < range.count())) { index = v; range = r; }
        if (!whole || v->size < whole->size) whole = v;
    }
    if (!index || (!loads && !places)) return std::nullopt;

    Value root = to;                                                    // under `| 1` and `& ~1`
    while ((root->kind == Kind::Or || root->kind == Kind::And || root->kind == Kind::Xor) && root->b->constant()) root = root->a;
    const bool pointers = root->kind == Kind::Load && root->bytes == 4;

    if (range.count() <= kLongest) {
        std::vector<Value> inside;                                      // did somebody compare it, or is it only a byte?
        collect(index, inside);
        const bool compared = std::any_of(s.facts.begin(), s.facts.end(), [&](const Fact& f) { return std::find(inside.begin(), inside.end(), f.value) != inside.end(); });
        Reader reader{m, i, to, index, isa, {}};
        bool over = false;
        for (uint64_t n = 0; n < range.count() && !over; ++n) {
            const Reader::Entry e = reader.entry(range.start() + uint32_t(n));
            over = e == Reader::Entry::Over;
            reader.table.holes += e == Reader::Entry::Hole;
        }
        Table& t = reader.table;
        t.pointers = pointers;
        if (!t.targets.empty() && (compared ? t.holes < t.targets.size() : t.holes == 0)) return t;
    }
    if (!loads) return into_code(m, i);

    // Nothing says where the table ends. As far as it makes sense, for the message that asks.
    for (const uint32_t stride : {1u, 4u}) {
        Reader reader{m, i, to, whole, isa, {}};
        uint32_t holes = 0;
        for (uint32_t n = 0; n < kGuessed; ++n) {
            const Reader::Entry e = reader.entry(n * stride);
            if (e == Reader::Entry::Good) { holes = 0; continue; }
            if (e != Reader::Entry::Hole || pointers || ++holes == 4) break;
        }
        if (reader.table.targets.size() < 2) continue;                  // an index that counts bytes
        reader.table.pointers = pointers;
        reader.table.counted = false;
        return reader.table;
    }
    return std::nullopt;
}

}  // namespace nue::legacy::arm::tool::a32
