// What an instruction that goes elsewhere means: a branch, a call, a return, a tail call or a switch. The value that goes to pc decides, and what is in lr at that moment.
#include "a32/analyse/walk.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
bool from_link(const Instr& i) { return (i.op == Op::Bx || i.op == Op::Mov) && i.rm == 14 && i.rs < 0 && i.shift == Shift::None; }
}  // namespace

void Walker::take_effects(Row& row) {
    row.saves_link |= m_.effects.link;
    row.saves_stack |= m_.effects.stack;
    row.stored.insert(row.stored.end(), m_.effects.places.begin(), m_.effects.places.end());
    m_.effects = {};
}
void Walker::name_either(std::vector<uint32_t>& keys, const Instr& i, Value to) const {
    if (const auto known = m_.either.find(to); known != m_.either.end())
        for (const uint32_t address : known->second) if (const uint32_t key = key_of(i, isa_, address); leads_to_code(image_, key)) keys.push_back(key);
}
std::string Walker::lines(const Instr& i, const std::vector<uint32_t>& targets) const {
    std::string text = fmt::format("[[switch]]\nat = 0x{:08X}\ntargets = [", i.pc | thumb_);
    for (size_t n = 0; n < targets.size(); ++n) text += fmt::format("{}0x{:08X}", n ? ", " : "", targets[n]);
    return text + "]";
}

// `mov lr, pc` or `add lr, pc, #n` directly before the jump, with its condition, or an address of the program that came into lr further up.
std::optional<uint32_t> Walker::link_of(const State& s, const Instr& i) const {
    Value v = s.r[14];
    uint32_t address = 0;
    if (is_leaf(v, Origin::Either, 14) && at_of(v) + (i.thumb ? 2 : 4) == i.pc) {       // movne lr, pc; bxne r12
        const auto before = rows_.find(at_of(v));
        if (before == rows_.end() || before->second.i.cond != i.cond) return std::nullopt;
        const Instr& b = before->second.i;
        if (b.target != kUnknown && b.data()) address = b.target;
        else if (b.op == Op::Mov && b.rm == 15 && b.shift == Shift::None) address = b.pc_read();
        else return std::nullopt;
    } else if (v->constant()) address = v->number();
    else return std::nullopt;
    if ((address & ~1u) == i.end()) return i.end() | thumb_;                            // Thumb's `mov lr, pc` leaves bit 0 clear, and what it calls comes back with mov pc, lr
    // Compilers use lr for anything between the calls of a function. In front of a branch only an address that was made from pc is a return address; in front of a jump
    // through a register a literal is one too: a handler that is to come back into another function than the one that calls it.
    if (!v->place() && (i.op == Op::B || image_.program().relocatable)) return std::nullopt;
    const uint32_t key = address & 1 ? address : i.thumb && i.op == Op::Mov ? address | 1 : address & ~3u;
    return leads_to_code(image_, key) ? std::optional<uint32_t>(key) : std::nullopt;
}

bool Walker::given(Row& row, const State& after, bool maybe, bool& on) {
    const Instr& i = row.i;
    auto it = options_.switches.find(i.pc | thumb_);
    if (it == options_.switches.end()) it = options_.switches.find(i.pc);
    if (it == options_.switches.end()) return false;
    const bool call = i.op == Op::Bl || i.op == Op::Blx;                                // to a helper: it comes back at one of them
    Site site{Way::Switch, i.target, i.end() | thumb_, {}};
    for (const uint64_t t : it->second) {
        const uint32_t key = call ? (uint32_t(t) & ~1u) | thumb_ : key_of(i, isa_, uint32_t(t));
        site.targets.push_back(key);
        if (call) row.landings.push_back(key);
    }
    for (const uint32_t key : site.targets) go(row, key, after);
    if (call && i.target != kUnknown) row.calls.push_back(i.target);
    row.site = std::move(site);
    on = maybe;
    return true;
}

// The guest is back from a call, with `after`. `s` is what holds when the call did not happen.
bool Walker::come_back(Row& row, State& s, State after, bool maybe, uint32_t back, uint32_t target) {
    if (silent_.count(row.i.pc) || (target != kUnknown && known_.no_return.count(target))) return maybe;
    if (back != (row.i.end() | thumb_)) { go(row, back, after); return maybe; }
    if (maybe) m_.join(s, after, row.i.pc, Origin::Either);
    else s = std::move(after);
    return true;
}

bool Walker::branch(Row& row, State& s, bool maybe) {
    const Instr& i = row.i;
    State t = s;
    if (maybe) { m_.assume(t, i.cond); m_.assume(s, i.cond ^ 1u); }
    const uint32_t behind = i.end() | thumb_;
    const std::optional<uint32_t> link = link_of(t, i);
    if (link && (*link == behind || outside(i.target & ~1u))) {                         // mov lr, pc; b f
        row.site = Site{Way::Call, i.target, *link, {}};
        row.calls.push_back(i.target);
        m_.call(t, i.pc);
        return come_back(row, s, std::move(t), maybe, *link, i.target);
    }
    if (!go(row, i.target, t)) {
        row.site = Site{Way::Jump, i.target, behind, {}};
        row.by_link |= is_leaf(t.r[14], Origin::Entry, 14);
        row.exits |= !image_.code(i.target & ~1u);
    }
    return maybe;
}

bool Walker::call(Row& row, State& s, bool maybe) {
    const Instr& i = row.i;
    State t = s;
    if (maybe) { m_.assume(t, i.cond); m_.assume(s, i.cond ^ 1u); }
    const uint32_t back = i.end() | thumb_;
    uint32_t to = i.target;
    Value v = nullptr;
    if (to == kUnknown) {
        v = i.op == Op::Blx ? m_.reg(t, i, i.rm) : m_.pool.make(Expr::Kind::Add, t.r[14], m_.pool.constant(i.imm));
        if (v && v->constant()) to = i.op == Op::BlSecond ? v->number() | 1 : i.op == Op::BlxSecond ? v->number() & ~3u : key_of(i, isa_, v->number());
    }
    bool on = true;
    if (given(row, t, maybe, on)) return on;
    // A Thumb branch reaches 2 KiB, so compilers go further with bl: `bls ok; bl default` before a switch. What is there never looks at lr: it leaves with the frame of
    // this function, and so it is a part of it.
    if (to != kUnknown && i.thumb && i.op == Op::Bl && known_.in_frames.count(to) && !known_.entries.count(to)) {
        row.site = Site{Way::Jump, to, back, {}};
        t.r[14] = m_.pool.leaf(Origin::Made, i.pc, 14);
        go(row, to, t);
        return false;
    }
    row.site = Site{Way::Call, to, back, {}};
    if (to == kUnknown) {
        row.unknown = true;
        if (v) if (const std::optional<Table> table = find_table(m_, t, i, v)) {
            (table->counted ? row.calls : row.maybe).assign(table->targets.begin(), table->targets.end());
            row.data.insert(table->reads.begin(), table->reads.end());
        }
        name_either(row.calls, i, v);
    } else {
        row.calls.push_back(to);
        if (const std::optional<Table> table = table_behind(to, t, back)) {
            row.site = Site{Way::Switch, to, back, table->targets};
            row.data.insert(table->reads.begin(), table->reads.end());
            row.table = true;
            row.landings = table->targets;
            if (!table->counted) row.troubles.push_back({Trouble::Length, i.pc, i.pc, lines(i, table->targets)});
            m_.call(t, i.pc);
            for (const uint32_t key : table->targets) go(row, key, t);
            return maybe;
        }
        // __call_via_rN: the register may say where that is
        const Instr first = image_.instruction(to);
        if (first.op == Op::Bx && first.rm < 14 && first.cond == kAlways) if (const Value through = t.r[size_t(first.rm)]; through->constant() && leads_to_code(image_, key_of(first, isa_, through->number())))
            row.calls.push_back(key_of(first, isa_, through->number()));
    }
    m_.call(t, i.pc);
    return come_back(row, s, std::move(t), maybe, back, to);
}

bool Walker::leave(Row& row, State& s, bool maybe) {
    const Instr& i = row.i;
    State t = s;
    if (maybe) { m_.assume(t, i.cond); m_.assume(s, i.cond ^ 1u); }
    const uint32_t behind = i.end() | thumb_;
    const std::optional<uint32_t> link = from_link(i) ? std::nullopt : link_of(t, i);
    const Value to = m_.step(t, i);
    take_effects(row);
    bool on = maybe;
    const auto way = [&](Way w, uint32_t target = kUnknown) { row.site = Site{w, target, link ? *link : behind, {}}; };
    const auto back_to_caller = [&](bool by_link, bool by_frame) {
        way(Way::Return);
        row.exits = true;
        row.by_link |= by_link;
        row.by_frame |= by_frame;
        return maybe;
    };

    if (!to || (i.data() && i.s) || (i.op == Op::Ldm && i.user)) {
        way(Way::ExceptionReturn);
        row.exits = row.by_link = true;
        return maybe;
    }
    if (given(row, t, maybe, on)) {
        if (const std::optional<Table> table = find_table(m_, t, i, to)) { row.data.insert(table->reads.begin(), table->reads.end()); row.table = true; }     // its words name no functions
        return on;
    }
    const bool next_is_back = link && *link == behind;
    if (!next_is_back) {
        if (is_leaf(to, Origin::Entry, 14)) return back_to_caller(true, false);
        if (to->kind == Expr::Kind::Leaf && origin_of(to) == Origin::Caller) {          // from above the frame. Taken off the stack: a return. Still there: an argument
            const Place sp = Machine::split(t.r[13]);
            if (is_leaf(sp.base, Origin::Entry, 13) && sp.offset > int32_t(at_of(to))) return back_to_caller(false, true);
        }
        if (to->kind == Expr::Kind::Leaf && origin_of(to) == Origin::Popped) return back_to_caller(true, false);
        // longjmp, and the second half of a switch of threads: the stack pointer and the place come out of the same memory.
        const auto loaded = [&](Value v) {
            if (v->kind != Expr::Kind::Leaf || origin_of(v) != Origin::Made) return false;
            const Op op = at_of(v) == i.pc ? i.op : rows_.count(at_of(v)) ? rows_.at(at_of(v)).i.op : Op::Nop;
            return op == Op::Ldm || op == Op::Ldr;
        };
        if (loaded(to) && loaded(t.r[13])) {
            way(Way::Jump);
            row.away = row.by_link = row.unknown = true;
            return maybe;
        }
        if (!to->constant() && (from_link(i) || (i.op == Op::Ldm && i.rn == 11))) return back_to_caller(true, false);       // r11: the old frame pointer
    }
    const std::optional<Table> table = next_is_back || to->constant() ? std::nullopt : find_table(m_, t, i, to);
    const bool cases = table && !of_functions(i, *table);
    if (link && !cases && (!to->constant() || next_is_back || outside(key_of(i, isa_, to->number()) & ~1u))) {
        const uint32_t target = to->constant() ? key_of(i, isa_, to->number()) : kUnknown;
        way(Way::Call, target);
        if (target != kUnknown) row.calls.push_back(target);
        else {
            row.unknown = true;
            if (const std::optional<Table> called = table ? table : find_table(m_, t, i, to)) {
                (called->counted ? row.calls : row.maybe).assign(called->targets.begin(), called->targets.end());
                row.data.insert(called->reads.begin(), called->reads.end());
            }
            name_either(row.calls, i, to);
        }
        m_.call(t, i.pc);
        return come_back(row, s, std::move(t), maybe, *link, target);
    }
    if (to->constant()) {
        const uint32_t key = key_of(i, isa_, to->number()), pc = key & ~1u;
        way(Way::Jump, key);
        if (!image_.code(pc)) { row.exits = row.by_link = true; return maybe; }
        if ((key & 1) == thumb_ && rows_.count(pc) && !outside(pc)) go(row, key, t);
        else {
            row.tails.push_back(key);                                                   // a veneer: what it goes to is a function
            row.by_link |= is_leaf(t.r[14], Origin::Entry, 14);
        }
        return maybe;
    }
    if (table) return jump_table(row, t, maybe, *table);
    way(Way::Jump);
    row.exits = row.unknown = row.by_link = true;
    name_either(row.tails, i, to);
    if (i.data() && i.op != Op::Mov) row.troubles.push_back({Trouble::Computed, i.pc, i.pc, lines(i, {})});     // arithmetic on pc: no function pointer looks like that
    return maybe;
}

// Addresses of cases, or of functions that this one ends in? A compiler puts the table of a switch behind the jump, and Thumb cases have bit 0 clear, which bx does not
// take. Anything else is a table of functions: at run time both work, because functions are found by their address.
bool Walker::of_functions(const Instr& i, const Table& table) const {
    if (!table.pointers) return false;
    const auto close_by = [&](uint32_t key) { const uint32_t pc = key & ~1u; return (key & 1) == thumb_ && pc >= start_ && pc < i.pc + 0x10000 && !(known_.entries.count(key) && key != key_); };
    const size_t here = size_t(std::count_if(table.targets.begin(), table.targets.end(), close_by));
    const bool behind = table.first() != kUnknown && table.first() > start_ && table.first() < i.pc + 0x1000;
    const bool inside = std::all_of(table.targets.begin(), table.targets.end(), [&](uint32_t key) { return (key & 1) == thumb_ && rows_.count(key & ~1u) && !outside(key & ~1u); });
    return !inside && !(behind && here * 2 >= table.targets.size()) && !(i.thumb && i.op != Op::Bx && here);
}

bool Walker::jump_table(Row& row, const State& after, bool maybe, const Table& table) {
    const Instr& i = row.i;
    if (of_functions(i, table)) {
        row.site = Site{Way::Jump, kUnknown, i.end() | thumb_, {}};
        (table.counted ? row.tails : row.maybe).assign(table.targets.begin(), table.targets.end());
        row.data.insert(table.reads.begin(), table.reads.end());
        row.exits = row.unknown = row.by_link = true;
        return maybe;
    }
    row.site = Site{Way::Switch, kUnknown, i.end() | thumb_, table.targets};
    row.data.insert(table.reads.begin(), table.reads.end());
    row.table = true;
    if (!table.counted) row.troubles.push_back({Trouble::Length, i.pc, i.pc, lines(i, table.targets)});
    for (const uint32_t key : table.targets) go(row, key, after);
    return maybe;
}

}  // namespace nue::legacy::arm::tool::a32
