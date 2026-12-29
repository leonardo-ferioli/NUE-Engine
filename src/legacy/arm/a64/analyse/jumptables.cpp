// A function is resolved as a whole, because the targets of one jump are ways to another: targets are added until none is new, then every jump is looked at again as if the ones that stayed
// unresolved could go anywhere, and what does not hold up then is taken back.
//
// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt).
#include "a64/analyse/jumptables.hpp"
#include "a64/analyse/facts.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::arm::tool::a64::find {
namespace {

constexpr uint32_t kDepth = 4;                                          // blocks before the one with the jump
constexpr uint32_t kWays = 32;                                          // ways that are tried for one jump
constexpr uint32_t kRounds = 8;

enum class Shape : uint8_t { Pointer, Table, Labels, Place };           // a value that was loaded whole; one worked out from a loaded one; loaded whole from a row of them; a place of the image

struct Step { uint32_t block = 0; int way = -1; };                      // way: a Graph::Way out of it, or -1 for the last

class Resolver {
public:
    Resolver(const Module& module, const Graph& graph, uint32_t limit, Pool& pool, Budget& budget, const std::vector<Pad>& pads)
        : module_(module), graph_(graph), limit_(limit), pool_(pool), budget_(budget), pads_(pads), solver_(module.memory, pool, budget) {}

    // From the instructions right before the jump alone, so that it does not depend on what else is known.
    Shape shape(uint32_t br, Value* value = nullptr) {
        State s(pool_);
        uint32_t from = br;
        for (; from > graph_.start && br - from < 256; from -= 4) if (const Flow f = module_.code.flow(from - 4); f != Flow::Next && f != Flow::Call && f != Flow::CallBy) break;
        budget_.spend((br - from) / 4 + 1);
        for (uint32_t o = from; o < br; o += 4) s.step(module_.code.word(o), o);
        const Value v = s.get(module_.code.word(br) >> 5 & 31, 64);
        if (value) *value = v;
        if (v->constant()) return v->value >= kImage && module_.code.has(int64_t(v->value - kImage)) ? Shape::Place : Shape::Pointer;
        const auto row = [&](Value load) { return load->x->op == Op::Add && (!load->x->y->constant() || module_.memory.inside(load->x->y->value)); };
        if (v->op == Op::Load && v->a == 8) return row(v) ? Shape::Labels : Shape::Pointer;       // [base, index, lsl #3] is a row of pointers; [base, #n] is a field of something
        if (v->op == Op::Select) return places(v) ? Shape::Table : Shape::Pointer;                // one of two places that the code names
        if (v->op != Op::Add && v->op != Op::Sub) return Shape::Pointer;
        bool place = false, open = false;
        pool_.visit(v, [&](Value n) {
            if (n->constant()) place = place || module_.memory.inside(n->value);
            else if (n->leaf()) open = true;
            else if (n->op == Op::Load) { open = true; place = place || row(n); }
        });
        return place && open ? Shape::Table : Shape::Pointer;
    }

    // Every place that the jump can go to, over all ways into its block.
    std::optional<Places> resolve(uint32_t br, const Facts* facts) {
        const uint32_t n = module_.code.word(br) >> 5 & 31;
        uint32_t ways = kWays;
        std::vector<Step> way{{graph_.block_of(br), -1}};
        std::optional<Places> r = explore(way, 0, n, facts, ways);
        if (!r || r->at.empty()) return {};
        for (const uint64_t a : r->at) if (a < kImage || a & 3 || !module_.code.runs(int64_t(a - kImage))) return {};
        return r;
    }

    // Facts for all jumps of this graph. Made when the first jump asks.
    const Facts* facts(const std::set<uint32_t>& open) {
        if (!facts_) facts_.emplace(module_, graph_, pool_, budget_, pads_, open);
        return facts_->settled() ? &*facts_ : nullptr;
    }

    // A table that nothing bounds. It goes on for as long as its entries lead into this function.
    std::optional<Places> until(uint32_t br, const Facts* facts, uint32_t& bytes) {
        return row(br, facts, bytes, [&](int64_t o) { return o > int64_t(graph_.start) && o < int64_t(limit_); });
    }
    // A table of functions: what `return kFunctions[n](a, b);` becomes when the compiler keeps distances instead of addresses. Its first entry leads into another function.
    bool functions(uint32_t br, const Facts* facts) {
        uint32_t bytes = 0;
        const auto p = row(br, facts, bytes, [&](int64_t o) { return o < int64_t(graph_.start) || o >= int64_t(limit_); });
        return p && bytes >= 4;
    }
    void table_at(uint64_t address) { tables_.insert(address); }

private:
    template <class F> std::optional<Places> row(uint32_t br, const Facts* facts, uint32_t& bytes, const F& wanted) {
        const uint32_t block = graph_.block_of(br);
        State s(pool_);
        if (facts) facts->enter(block, s);
        run(s, {block, -1});
        const Value v = s.get(module_.code.word(br) >> 5 & 31, 64);
        std::set<uint64_t> stops = tables_;
        for (uint32_t k = 0; k < graph_.blocks.size(); ++k) if (graph_.blocks[k].first > br) { stops.insert(kImage + graph_.blocks[k].first); break; }    // code behind the jump
        return solver_.until(v, stops, [&](uint64_t a) {
            const int64_t o = int64_t(a - kImage);
            return a >= kImage && !(o & 3) && wanted(o) && module_.code.runs(o) && module_.code.word(o);
        }, bytes);
    }
    bool places(Value v) const { return v->op == Op::Select ? places(v->x) && places(v->y) : v->constant() && memory_place(v->value); }
    bool memory_place(uint64_t address) const { return address >= kImage && module_.code.has(int64_t(address - kImage)); }
    void run(State& s, const Step& step) {
        const Graph::Block& b = graph_.blocks[step.block];
        budget_.spend((b.last - b.first) / 4 + 1);
        for (uint32_t o = b.first; o < b.last; o += 4) s.step(module_.code.word(o), o);
        if (step.way < 0) return;
        const Flow f = module_.code.flow(b.last);
        if (step.way != Graph::Always) s.edge(module_.code.word(b.last), step.way == Graph::Taken);
        else if (f == Flow::Next || f == Flow::Call || f == Flow::CallBy) s.step(module_.code.word(b.last), b.last);
    }
    std::optional<Places> explore(std::vector<Step>& way, uint32_t depth, uint32_t n, const Facts* facts, uint32_t& ways) {
        if (!ways) return {};
        --ways;
        State s(pool_);
        if (facts) facts->enter(way.front().block, s);
        for (const Step& step : way) run(s, step);
        const Value target = s.get(n, 64);
        if (auto r = solver_.solve(target, s, false)) return r;
        const Graph::Block& top = graph_.blocks[way.front().block];
        if (depth < kDepth && !top.entered && !top.in.empty()) {
            Places all;
            bool complete = true;
            for (const Graph::In& i : top.in) {
                way.insert(way.begin(), Step{i.block, i.way});
                auto r = explore(way, depth + 1, n, facts, ways);
                way.erase(way.begin());
                if (!r) { complete = false; break; }
                all.at.merge(r->at);
                all.read.insert(all.read.end(), r->read.begin(), r->read.end());
                all.by_pointer = all.by_pointer || r->by_pointer;
            }
            if (complete) return all;
        }
        return solver_.solve(target, s, true);
    }

    const Module& module_;
    const Graph& graph_;
    const uint32_t limit_;
    Pool& pool_;
    Budget& budget_;
    const std::vector<Pad>& pads_;
    Solver solver_;
    std::optional<Facts> facts_;
    std::set<uint64_t> tables_;
};

std::set<uint32_t> offsets(const std::set<uint64_t>& at) {
    std::set<uint32_t> out;
    for (const uint64_t a : at) out.insert(uint32_t(a - kImage));
    return out;
}
bool covers(const std::set<uint32_t>& all, const std::set<uint32_t>& some) { return std::includes(all.begin(), all.end(), some.begin(), some.end()); }

}  // namespace

Jumps resolve_jumps(const Module& module, Graph& graph, uint32_t start, uint32_t limit, const std::set<uint32_t>& roots, const Targets& told, const std::vector<Pad>& pads, Pool& pool) {
    Jumps out;
    Targets found;                                                      // of the tables, beside what was told
    std::map<uint32_t, std::vector<Read>> read;
    std::map<uint32_t, Shape> shapes;
    std::map<uint32_t, std::string> values;
    std::set<uint32_t> unbounded, dead, pointers, doubtful;             // pointers: rows of functions, not of labels. doubtful: without a bound, and read as far as that made sense
    Budget budget;
    const auto all = [&] { Targets t = found; for (const auto& [at, to] : told) t[at] = to; return t; };
    const auto walked = [&] { graph = walk(module, start, limit, roots, all()); };
    const auto inside = [&](const std::set<uint32_t>& to) { return std::all_of(to.begin(), to.end(), [&](uint32_t o) { return o > start && o < limit; }); };
    walked();
    pool.clear();

    // The jumps of the graph that a table may be behind.
    const auto computed = [&](Resolver& r) {
        std::vector<uint32_t> list;
        for (const uint32_t br : graph.jumps) {
            if (told.count(br)) continue;
            auto it = shapes.find(br);
            if (it == shapes.end()) {
                Value v = nullptr;
                it = shapes.emplace(br, r.shape(br, &v)).first;
                if (it->second != Shape::Pointer) values[br] = shown(v);
            }
            if (it->second != Shape::Pointer && !pointers.count(br)) list.push_back(br);
        }
        return list;
    };
    // Looks at each jump again with the ways that are known. A row of whole addresses is a table only when they are places in the function: else it holds functions, and what
    // the guest puts there later is as good.
    const auto look = [&](Resolver& r, const std::vector<uint32_t>& list, const std::set<uint32_t>& open) {
        std::map<uint32_t, std::optional<Places>> result;
        for (const uint32_t br : list) {
            auto p = r.resolve(br, nullptr);
            if (!p) if (const Facts* const f = r.facts(open)) p = r.resolve(br, f);
            if (p && p->by_pointer && !inside(offsets(p->at))) {
                const auto first = std::min_element(p->read.begin(), p->read.end(), [](const Read& a, const Read& b) { return a.address < b.address; });
                const auto to = module.memory.pointer(first->address);
                if (!to || !inside({*to})) pointers.insert(br);         // else a row of labels, looked at too far because an index that is a byte could be 255
                p.reset();
            }
            result[br] = std::move(p);
        }
        return result;
    };

    try {
        for (uint32_t round = 0; round < kRounds && !graph.jumps.empty(); ++round) {
            Resolver r(module, graph, limit, pool, budget, pads);
            const std::vector<uint32_t> list = computed(r);
            if (list.empty()) break;
            bool grown = false;
            for (auto& [br, p] : look(r, list, {})) {
                if (!p) continue;
                const std::set<uint32_t> to = offsets(p->at);
                std::set<uint32_t>& known = found[br];
                read[br] = std::move(p->read);
                if (covers(known, to)) continue;
                known.insert(to.begin(), to.end());
                grown = true;
            }
            if (!grown) {                                               // what has no bound comes last: the other tables say where it has to end
                for (const auto& [br, entries] : read) if (!entries.empty()) r.table_at(std::min_element(entries.begin(), entries.end(), [](const Read& a, const Read& b) { return a.address < b.address; })->address);
                for (const uint32_t br : list) {
                    if (found.count(br) || pointers.count(br) || doubtful.count(br)) continue;
                    uint32_t bytes = 0;
                    auto p = r.until(br, r.facts({}), bytes);
                    const bool labels = shapes[br] == Shape::Labels;
                    if (!p) { if (labels || r.functions(br, r.facts({}))) pointers.insert(br); continue; }
                    if (bytes < 4 || p->at.size() < 2) {                // two bytes lead somewhere near whatever they are: not enough to believe in
                        Unresolved u;
                        u.at = br;
                        u.read = offsets(p->at);
                        out.unresolved.push_back(std::move(u));
                        doubtful.insert(br);
                        continue;
                    }
                    found[br] = offsets(p->at);
                    read[br] = std::move(p->read);
                    unbounded.insert(br);
                    grown = true;
                }
                if (!grown) break;
            }
            walked();
        }
        bool settled = graph.jumps.empty();
        for (uint32_t round = 0; round < kRounds && !settled; ++round) {
            Resolver r(module, graph, limit, pool, budget, pads);
            const std::vector<uint32_t> list = computed(r);
            std::set<uint32_t> open;
            std::vector<uint32_t> bounded;
            for (const uint32_t br : list) {
                if (!found.count(br)) open.insert(br);
                if (!unbounded.count(br)) bounded.push_back(br);
            }
            bool changed = false;
            for (auto& [br, p] : look(r, bounded, open)) {
                const auto known = found.find(br);
                if (!p) {
                    if (known != found.end()) { found.erase(known); read.erase(br); dead.insert(br); changed = true; }
                    continue;
                }
                const std::set<uint32_t> to = offsets(p->at);
                if (dead.count(br) || (known != found.end() && covers(known->second, to))) continue;
                found[br].insert(to.begin(), to.end());
                read[br] = std::move(p->read);
                changed = true;
            }
            settled = !changed;
            if (changed) walked();
        }
        if (!settled) throw Budget::Spent{};
    } catch (const Budget::Spent&) {                                    // nothing is certain then
        found.clear();
        read.clear();
        unbounded.clear();
        out.unresolved.clear();
        walked();
    }

    for (const uint32_t br : graph.jumps) {
        if (told.count(br) || found.count(br) || pointers.count(br)) continue;
        const auto s = shapes.find(br);
        if (s != shapes.end() && s->second == Shape::Pointer) continue;
        auto u = std::find_if(out.unresolved.begin(), out.unresolved.end(), [&](const Unresolved& e) { return e.at == br; });
        if (u == out.unresolved.end()) { out.unresolved.push_back({}); u = std::prev(out.unresolved.end()); u->at = br; }
        if (const auto v = values.find(br); v != values.end()) u->value = v->second;
    }
    std::erase_if(out.unresolved, [&](const Unresolved& u) { return found.count(u.at) || !std::binary_search(graph.jumps.begin(), graph.jumps.end(), u.at); });
    for (auto& [br, list] : read) out.read.insert(out.read.end(), list.begin(), list.end());
    out.targets = all();
    out.unbounded = std::move(unbounded);
    return out;
}

}  // namespace nue::legacy::arm::tool::a64::find
