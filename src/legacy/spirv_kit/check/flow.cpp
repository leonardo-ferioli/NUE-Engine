// The ways through a function. A shader's branches are structured (2.11 of the specification): every choice names the block where its ways meet, every loop also the
// one that leads back, and a construct is left only by those doors. And every id is made on each way to its use, which is what "defined before use" means here.
#include "check/check.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {
namespace {

class Flow {
public:
    Flow(const Program& p, const Routine& r) : p_(p), r_(r), self_(p.ids[r.id].routine) {}

    void run() {
        find_order();
        find_dominators();
        check_headers();
        for (const uint32_t b : order_) for (const uint32_t t : r_.blocks[b].next) check_edge(b, t);
        for (const uint32_t b : order_) check_choice(b);
        check_uses();
    }

private:
    const Block& block(uint32_t b) const { return r_.blocks[b]; }
    const Instruction& last(uint32_t b) const { return r_.code[block(b).last]; }
    std::string label(uint32_t b) const { return "block " + p_.show(block(b).label); }
    uint32_t number(Id label_id) const { return p_.ids[label_id].slot; }
    bool reached(uint32_t b) const { return rank_[b] != kNone; }
    bool is_loop(uint32_t b) const { return block(b).proceed != 0; }

    void find_order() {                                       // reverse postorder of what the first block leads to
        const size_t n = r_.blocks.size();
        rank_.assign(n, kNone);
        from_.assign(n, {});
        for (uint32_t b = 0; b < n; ++b)
            for (const uint32_t t : block(b).next) if (std::find(from_[t].begin(), from_[t].end(), b) == from_[t].end()) from_[t].push_back(b);
        std::vector<uint8_t> seen(n);
        std::vector<std::pair<uint32_t, uint32_t>> way{{0, 0}};
        seen[0] = 1;
        while (!way.empty()) {
            auto& [b, next] = way.back();
            if (next == block(b).next.size()) { order_.push_back(b); way.pop_back(); continue; }
            const uint32_t t = block(b).next[next++];
            if (!seen[t]) { seen[t] = 1; way.push_back({t, 0}); }
        }
        std::reverse(order_.begin(), order_.end());
        for (uint32_t i = 0; i < order_.size(); ++i) rank_[order_[i]] = i;
    }

    // Cooper, Harvey and Kennedy's algorithm; then each block gets an interval that holds those of the blocks it dominates.
    void find_dominators() {
        const size_t n = r_.blocks.size();
        above_.assign(n, kNone);
        above_[0] = 0;
        for (bool changed = true; changed;) {
            changed = false;
            for (const uint32_t b : order_) {
                if (!b) continue;
                uint32_t best = kNone;
                for (uint32_t f : from_[b]) {
                    if (!reached(f) || above_[f] == kNone) continue;
                    if (best == kNone) { best = f; continue; }
                    uint32_t g = best;
                    while (f != g) {
                        while (rank_[f] > rank_[g]) f = above_[f];
                        while (rank_[g] > rank_[f]) g = above_[g];
                    }
                    best = f;
                }
                if (above_[b] != best) { above_[b] = best; changed = true; }
            }
        }
        size_.assign(n, 1);
        first_.assign(n, 0);
        for (size_t i = order_.size(); i-- > 1;) size_[above_[order_[i]]] += size_[order_[i]];
        std::vector<uint32_t> free(n);
        for (const uint32_t b : order_) {
            if (b) { first_[b] = free[above_[b]]; free[above_[b]] += size_[b]; }
            free[b] = first_[b] + 1;
        }
        for (const uint32_t b : order_)
            if (b && above_[b] > b) fail(block(b).at, "OpLabel: " + label(b) + " stands before " + label(above_[b]) + ", through which every way to it goes");
    }
    bool dominates(uint32_t a, uint32_t b) const { return reached(a) && reached(b) && first_[a] <= first_[b] && first_[b] < first_[a] + size_[a]; }
    bool inside(uint32_t header, uint32_t b) const { return dominates(header, b) && !dominates(number(block(header).merge), b); }

    void check_headers() {
        std::map<Id, uint32_t> meets;
        for (uint32_t b = 0; b < r_.blocks.size(); ++b) {
            const Block& h = block(b);
            if (!h.merge) continue;
            const Instruction& merge = r_.code[h.last - 1];
            if (const auto [it, fresh] = meets.try_emplace(h.merge, b); !fresh) fail(merge, p_.show(h.merge) + " is the merge block of " + label(it->second) + " already");
            if (h.merge == h.label || h.merge == h.proceed) fail(merge, "its merge block is " + std::string(h.merge == h.label ? "itself" : "its continue target"));
            if (!reached(b)) continue;
            if (const uint32_t m = number(h.merge); reached(m) && !dominates(b, m)) fail(merge, "there is a way to its merge block " + p_.show(h.merge) + " that does not go through " + label(b));
            if (h.proceed) if (const uint32_t c = number(h.proceed); reached(c) && !dominates(b, c)) fail(merge, "there is a way to its continue target " + p_.show(h.proceed) + " that does not go through " + label(b));
        }
        for (const uint32_t t : order_) {                     // ways back
            uint32_t back = 0;
            for (const uint32_t b : from_[t]) {
                if (!reached(b) || rank_[b] < rank_[t]) continue;
                if (!dominates(t, b)) fail(last(b), "goes into the middle of a loop, to " + label(t));
                if (!is_loop(t)) fail(last(b), "goes back to " + label(t) + ", which has no OpLoopMerge");
                if (++back > 1) fail(last(b), "a second way back to " + label(t));
                if (!dominates(number(block(t).proceed), b)) fail(last(b), "goes back to " + label(t) + " without passing its continue target " + p_.show(block(t).proceed));
            }
        }
    }

    // The headers whose constructs hold a block, the innermost first; the innermost loop; the innermost switch in it.
    struct Around { std::vector<uint32_t> headers; uint32_t loop = kNone, chooser = kNone; };
    Around around(uint32_t b) const {
        Around a;
        for (uint32_t h = b;; h = above_[h]) {
            if (block(h).merge && inside(h, b)) {
                a.headers.push_back(h);
                if (a.loop == kNone && is_loop(h)) a.loop = h;
                if (a.loop == kNone && a.chooser == kNone && last(h).op == OpSwitch) a.chooser = h;
            }
            if (!h) return a;
        }
    }

    void check_edge(uint32_t b, uint32_t t) const {
        const Around a = around(b);
        const Id to = block(t).label;
        const bool leaves_loop = a.loop != kNone && (to == block(a.loop).merge || to == block(a.loop).proceed || t == a.loop);
        const bool leaves_switch = a.chooser != kNone && to == block(a.chooser).merge;
        for (const uint32_t h : a.headers) {
            if (inside(h, t) || to == block(h).merge) continue;
            if (!is_loop(h) && (leaves_loop || leaves_switch)) continue;
            fail(last(b), "goes from " + label(b) + " to " + p_.show(to) + ", out of the " + (is_loop(h) ? "loop" : "choice") + " of " + label(h) + ", which is left by " + p_.show(block(h).merge));
        }
        if (a.loop == kNone) return;
        const uint32_t c = number(block(a.loop).proceed);
        if (dominates(c, b) && !dominates(c, t) && t != a.loop && to != block(a.loop).merge)
            fail(last(b), "goes from the continue part of the loop of " + label(a.loop) + " back into its body");
    }

    // A choice without OpSelectionMerge has one way that leaves: break, continue, or the end of the construct around it.
    void check_choice(uint32_t b) const {
        const Block& x = block(b);
        const Instruction& in = last(b);
        if (x.merge && !x.proceed) return;
        if (in.op == OpSwitch) fail(in, "without OpSelectionMerge");
        if (in.op != OpBranchConditional || x.next[0] == x.next[1]) return;
        const Around a = around(b);
        for (const uint32_t t : x.next) {
            for (const uint32_t h : a.headers)
                if (block(h).merge == block(t).label || block(h).proceed == block(t).label || (is_loop(h) && t == h)) return;
            if (a.chooser != kNone && std::find(block(a.chooser).next.begin(), block(a.chooser).next.end(), t) != block(a.chooser).next.end()) return;
        }
        fail(in, "without OpSelectionMerge, and neither way leaves the construct around " + label(b));
    }

    void check_uses() {
        std::vector<uint32_t> made(p_.ids.size(), kNone), in_block(r_.code.size());
        for (uint32_t b = 0; b < r_.blocks.size(); ++b)
            for (uint32_t i = block(b).first; i <= block(b).last; ++i) {
                in_block[i] = b;
                if (r_.code[i].result) made[r_.code[i].result] = i;
            }
        std::vector<isa::Piece> pieces;
        for (uint32_t i = 0; i < r_.code.size(); ++i) {
            const Instruction& in = r_.code[i];
            const uint32_t b = in_block[i];
            if (in.op == OpPhi) { check_phi(in, b, made, in_block); continue; }
            each_id(p_, in, pieces, [&](Id id) {
                if (!mine(in, id) || made[id] == kNone || !reached(b)) return;      // a parameter is there from the beginning
                const uint32_t from = in_block[made[id]];
                if (from == b ? made[id] >= i : !dominates(from, b)) fail(in, p_.show(id) + " is not defined on every way to here");
                if (from != b && p_.type_of(id).kind == Kind::SampledImage && in.op != OpImage && p_.ids[id].what == What::Value && r_.code[made[id]].op == OpSampledImage)
                    fail(in, "the sampled image " + p_.show(id) + " was made in another block");
            });
        }
    }

    // Whether an id is a value of this function. One of another function, or one that nothing defines, is refused.
    bool mine(const Instruction& in, Id id) const {
        const IdInfo& info = p_.ids[id];
        if (info.what == What::Nothing) fail(in, p_.show(id) + " is never defined");
        if (info.what != What::Value) return false;
        if (info.routine != self_) fail(in, p_.show(id) + " belongs to another function");
        return true;
    }

    void check_phi(const Instruction& in, uint32_t b, const std::vector<uint32_t>& made, const std::vector<uint32_t>& in_block) const {
        if (!b) fail(in, "in the first block, to which nothing goes");
        std::set<uint32_t> parents;
        for (size_t i = 0; i + 1 < in.args.size(); i += 2) {
            const Id value = in.args[i], parent = in.args[i + 1];
            if (!p_.is(parent, What::Label) || p_.ids[parent].routine != self_) fail(in, p_.show(parent) + " is no block of this function");
            const uint32_t f = number(parent);
            if (std::find(from_[b].begin(), from_[b].end(), f) == from_[b].end()) fail(in, label(f) + " does not go to " + label(b));
            if (!parents.insert(f).second) fail(in, label(f) + " is named twice");
            if (mine(in, value) && made[value] != kNone && reached(f) && !dominates(in_block[made[value]], f)) fail(in, p_.show(value) + " is not defined on every way through " + label(f));
        }
        if (parents.size() != from_[b].size()) fail(in, "names " + std::to_string(parents.size()) + " of the " + std::to_string(from_[b].size()) + " blocks that go to " + label(b));
    }

    const Program& p_;
    const Routine& r_;
    uint32_t self_;
    std::vector<uint32_t> order_, rank_, above_, first_, size_;     // above_: the closest block through which every way goes
    std::vector<std::vector<uint32_t>> from_;                       // the blocks that lead to one
};

}  // namespace

void check_flow(const Program& p, const Routine& r) { Flow(p, r).run(); }

}  // namespace nue::legacy::spirv::detail
