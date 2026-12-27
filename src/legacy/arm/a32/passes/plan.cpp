// Everything that is decided about a function before a line of it is written: where something jumps, where the guest can come back to, which comparisons become part of
// the next instruction's condition, and where time passes.
#include "a32/passes/passes.hpp"

#include <utility>

namespace nue::legacy::arm::tool::a32 {
namespace {

struct Row { const Instr* i; Transfer t; Step* step; };

struct Planner {
    const Unit& unit;
    const Image& image;
    const Analysis& analysis;
    const CodeFunction& function;
    Plan out;
    std::vector<Row> rows;

    bool here(uint32_t key) const { return reach(function, analysis, key) == Reach::Here; }
    void label(uint32_t key) { if (here(key)) out.steps[key & ~1u].label = true; }
    // The function's own key is not a landing: its row in the table is the function's.
    void land(uint32_t key) { if (key != function.key && here(key)) out.landings.insert(key); }
    static uint32_t end(const Row& r) { return r.i->end() | uint32_t(r.i->thumb); }
    static uint32_t key(const Row& r) { return r.i->pc | uint32_t(r.i->thumb); }
    bool adjacent(size_t n) const { return n + 1 < rows.size() && rows[n + 1].i->pc == rows[n].i->end(); }

    void labels() {
        if (function.first() != (function.key & ~1u)) label(function.key);
        for (size_t n = 0; n < rows.size(); ++n) {
            const Row& r = rows[n];
            if (r.t.kind == Transfer::Jump && r.t.target != kUnknown) label(r.t.target);
            if (r.t.targets) for (const uint32_t t : *r.t.targets) label(t);
            if (r.t.kind == Transfer::Call && !r.t.targets && (r.t.back & ~1u) != r.i->end()) label(r.t.back);
            if (falls(*r.i, r.t) && !adjacent(n)) label(end(r));                         // a literal pool lies between, or this instruction overlaps the next
        }
    }
    // With landings = "all" the guest can leave at every call, system call and poll, and find the place again. The polls of `blocks` come later.
    void places() {
        for (const uint32_t key : function.landings) land(key);
        // The callee goes to one of these by its own arithmetic. When the frame of the call is gone by then, the table of functions has to know them.
        for (const Row& r : rows) if (r.t.kind == Transfer::Call && r.t.targets) for (const uint32_t t : *r.t.targets) land(t);
        if (unit.options.landings != Landings::All) return;
        const bool loops = unit.options.safe_points == SafePoints::Loops;
        for (const Row& r : rows) {
            if (r.t.kind == Transfer::Call) land(r.t.back);
            if (r.i->op == Op::Svc || r.i->op == Op::Mcr || (r.i->op == Op::Msr && !r.i->saved && (r.i->fields & 1))) land(end(r));
            if (loops && r.t.kind == Transfer::Jump && r.t.target != kUnknown && (r.t.target & ~1u) <= r.i->pc) land(r.t.target);
            if (loops && r.t.targets) for (const uint32_t t : *r.t.targets) if ((t & ~1u) <= r.i->pc) land(t);
        }
    }
    void comparisons() {
        for (size_t n = 0; n + 1 < rows.size(); ++n) {
            const Instr &before = *rows[n].i, &i = *rows[n + 1].i;
            Step& step = *rows[n + 1].step;
            if (!adjacent(n) || before.cond != kAlways || rows[n].t.kind != Transfer::None || i.cond == kAlways || step.label) continue;
            const uint32_t others = step.live | flags_read(i);                          // who else reads them
            if ((others & flags_written(before)) || !can_compare(before, i.cond)) continue;
            step.compare = &before;
            rows[n].step->live = others;
        }
    }
    bool ends_block(const Row& r, int region, const Costs& costs) const {
        if (r.t.kind != Transfer::None || r.i->op == Op::Svc) return true;
        if (!costs.io_ends_block) return false;
        if (r.i->op == Op::Mrc || r.i->op == Op::Mcr) return true;
        return region == 0x04 || (region == kUnknownRegion && costs.io_ends_block > 1);
    }
    // One poll in each block, before the instruction that ends it, with the cycles of both. A comparison that is part of that instruction's condition stays behind the
    // poll with it, because the flags are not there to be found again.
    void time(const Costs& costs) {
        const std::map<uint32_t, int> memory = regions(function, image);
        const auto region = [&](const Row& r) { const auto it = memory.find(r.i->pc); return it == memory.end() ? kStackRegion : it->second; };
        uint32_t spent = 0;
        for (size_t n = 0; n < rows.size(); ++n) {
            const size_t last = n + 1 < rows.size() && rows[n + 1].step->compare ? n + 1 : n;
            Step& first = *rows[n].step;
            bool ends = false;
            for (size_t k = n; k <= last; ++k) {
                const int where = region(rows[k]);
                const Cost own = cost(*rows[k].i, rows[k].t, costs, where);
                spent += own.always;
                rows[k].step->when = own.when;
                ends |= ends_block(rows[k], where, costs);
            }
            if (ends) { first.poll = true; first.spent = spent; spent = 0; }
            const Row& r = rows[last];
            if (spent && falls(*r.i, r.t) && (!adjacent(last) || rows[last + 1].step->label)) { r.step->after = Step::Poll; r.step->after_spent = spent; spent = 0; }
            else if (!falls(*r.i, r.t)) spent = 0;
            n = last;
        }
        for (size_t n = 0; n + 1 < rows.size(); ++n) if (rows[n].step->after == Step::Poll && adjacent(n) && rows[n + 1].step->poll) rows[n].step->after = Step::Spend;      // it polls itself
        if (unit.options.landings != Landings::All) return;
        for (const Row& r : rows) {
            if (r.step->poll) land(key(r));
            if (r.step->after == Step::Poll) land(end(r));
        }
    }
};

}  // namespace

Plan plan(const Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const ProgramFlags& flags, const Costs& costs) {
    Planner p{unit, image, analysis, function, {}, {}};
    const std::map<uint32_t, uint32_t> live = live_flags(function, analysis, image, flags);
    p.rows.reserve(function.code.size());
    for (const auto& [pc, i] : function.code) {
        Step& step = p.out.steps[pc];
        step.live = live.at(pc);
        p.rows.push_back({&i, transfer(function, i, image), &step});
    }
    p.labels();
    p.places();
    for (const uint32_t key : p.out.landings) p.out.steps[key & ~1u].label = true;
    p.comparisons();
    if (unit.options.safe_points == SafePoints::Blocks) p.time(costs);
    // Who comes back to a place with a poll before it was away in that poll, whose cycles are paid. Coming back from a call to such a place leaves one short block unpaid;
    // the other way round, a console that leaves in every poll would never get past it.
    for (const uint32_t key : p.out.landings) { Step& step = p.out.steps[key & ~1u]; (step.poll ? step.resume : step.label) = true; }
    return std::move(p.out);
}

}  // namespace nue::legacy::arm::tool::a32
