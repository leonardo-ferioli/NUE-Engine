// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt).
#include "a64/analyse/facts.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::arm::tool::a64::find {
namespace {

// The value "some number below 2^32" as a fact. It is compared by its address and never enters an expression.
const Node kNarrowNode{};
constexpr const Node* kNarrow = &kNarrowNode;

// Made of constants and names only, and small: what is larger gets a name of its own.
bool clean(Value v, uint32_t depth = 8) {
    if (v->op == Op::Const || v->op == Op::Named || v->op == Op::NamedLow) return true;
    if (v->leaf() || v->op == Op::Load || v->op == Op::OneOf || !depth) return false;
    for (const Value k : {v->x, v->y, v->z}) if (k && !clean(k, depth - 1)) return false;
    return true;
}
bool names(Value v, uint32_t offset) {                                  // the value that the instruction at `offset` wrote is part of it
    if (v->op == Op::Named || v->op == Op::NamedLow) return v->value == offset;
    if (v->leaf()) return false;
    for (const Value k : {v->x, v->y, v->z}) if (k && k->depth < 10 && names(k, offset)) return true;
    return false;
}

Known known_of(const State& s) {
    Known out;
    for (size_t r = 0; r < 31; ++r) {
        const Value v = s.regs[r];
        if (clean(v) || v->op == Op::OneOf) out.of[r] = v;
        else if (v->op == Op::Zero) out.of[r] = kNarrow;
    }
    return out;
}
const std::vector<uint64_t>* set_of(Value v, std::vector<uint64_t>& one) {
    if (v == kNarrow) return nullptr;
    if (v->op == Op::OneOf) return v->set;
    if (!v->constant()) return nullptr;
    one = {v->value};
    return &one;
}
bool is_narrow(Value v) { return v == kNarrow || v->op == Op::Zero || (v->constant() && v->value <= ones(32)) || (v->op == Op::OneOf && v->set->back() <= ones(32)); }

void meet(Pool& pool, std::optional<Known>& into, const std::optional<Known>& with) {
    if (!with) return;
    if (!into) { into = with; return; }
    for (uint32_t r = 0; r < 31; ++r) {
        Value& a = into->of[r];
        const Value b = with->of[r];
        if (a == b) continue;
        if (!a || !b) { a = nullptr; continue; }
        std::vector<uint64_t> one, other;
        const std::vector<uint64_t>* const x = set_of(a, one);
        const std::vector<uint64_t>* const y = set_of(b, other);
        if (x && y) {
            std::vector<uint64_t> all;
            std::set_union(x->begin(), x->end(), y->begin(), y->end(), std::back_inserter(all));
            if (all.size() <= 8) { a = pool.one_of(r, std::move(all)); continue; }
        }
        a = is_narrow(a) && is_narrow(b) ? kNarrow : nullptr;
    }
}

}  // namespace

void Facts::enter(const Known& known, Pool& pool, State& state) {
    for (uint32_t r = 0; r < 31; ++r) {
        const Value v = known.of[r];
        if (!v) continue;
        if (v == kNarrow) state.regs[r] = pool.zero(pool.low(pool.entry(r)));
        else state.regs[r] = v->op == Op::OneOf ? pool.one_of(r, *v->set) : v;
    }
}
void Facts::enter(uint32_t block, State& state) const { if (settled_ && in_[block]) enter(*in_[block], pool_, state); }

// Forward over the blocks until nothing changes, taking what every way into a block agrees on; blocks that were not reached yet are not asked. A value that is more than constants and names
// gets the name of the instruction that wrote it, so that copies of it stay equal in later blocks; when that instruction runs again the name means something new, and
// whatever was made of the old one is forgotten. A landing pad is entered from the calls that it guards.
Facts::Facts(const Module& module, const Graph& graph, Pool& pool, Budget& budget, const std::vector<Pad>& pads, const std::set<uint32_t>& open) : pool_(pool) {
    const size_t count = graph.blocks.size();
    in_.resize(count);
    std::vector<std::optional<Known>> out(count);
    std::map<uint32_t, Known> at_calls;                                 // of the registers that a call keeps
    std::set<uint32_t> named;                                           // instructions whose values have names
    std::vector<std::vector<const Pad*>> pads_of(count);
    for (const Pad& p : pads) if (graph.reaches(p.at)) pads_of[graph.block_of(p.at)].push_back(&p);
    std::vector<bool> followed(count, false);
    for (uint32_t round = 0; round < 64; ++round) {
        budget.spend(int64_t(count));
        bool changed = false;
        std::optional<Known> anywhere;
        for (const uint32_t br : open) if (graph.reaches(br)) meet(pool, anywhere, out[graph.block_of(br)]);
        for (uint32_t n = 0; n < count; ++n) {
            const Graph::Block& b = graph.blocks[n];
            std::optional<Known> d;
            if (b.entered && pads_of[n].empty()) d.emplace();
            else {
                for (const Graph::In& i : b.in) meet(pool, d, out[i.block]);
                for (const Pad* const p : pads_of[n]) for (auto it = at_calls.lower_bound(p->from); it != at_calls.end() && it->first < p->to; ++it) meet(pool, d, it->second);
                meet(pool, d, anywhere);
                if (!d) continue;
            }
            if (followed[n] && in_[n] && *in_[n] == *d) continue;
            in_[n] = d;
            followed[n] = true;
            budget.spend((b.last - b.first) / 4 + 1);
            State s(pool);
            enter(*d, pool, s);
            for (uint32_t offset = b.first; offset <= b.last; offset += 4) {
                const Flow f = module.code.flow(offset);
                if (f == Flow::Call || f == Flow::CallBy) {
                    Known kept = known_of(s);
                    for (uint32_t r = 0; r < 31; ++r) if (r < 19 || r == 30) kept.of[r] = nullptr;
                    if (const auto it = at_calls.find(offset); it == at_calls.end() || !(it->second == kept)) { at_calls[offset] = kept; changed = true; }
                } else if (f != Flow::Next) break;
                const std::array<Value, 32> before = s.regs;
                s.step(module.code.word(offset), offset);
                std::array<bool, 31> written{};
                for (uint32_t r = 0; r < 31; ++r) {
                    const Value v = s.regs[r];
                    if (v == before[r]) continue;
                    written[r] = true;
                    if (v->op == Op::OneOf || clean(v)) continue;
                    s.regs[r] = v->op == Op::Zero ? pool.zero(pool.named(offset, r, true)) : pool.named(offset, r, false);
                    named.insert(offset);
                }
                if (named.count(offset)) for (uint32_t r = 0; r < 31; ++r) if (!written[r] && names(s.regs[r], offset)) s.regs[r] = pool.unknown();
            }
            const Known after = known_of(s);
            if (!out[n] || !(*out[n] == after)) { out[n] = after; changed = true; }
        }
        if (!changed) { settled_ = true; return; }
    }
}

}  // namespace nue::legacy::arm::tool::a64::find
