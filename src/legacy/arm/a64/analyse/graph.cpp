#include "a64/analyse/graph.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {

uint32_t Graph::block_of(uint32_t offset) const {
    const auto it = std::upper_bound(blocks.begin(), blocks.end(), offset, [](uint32_t o, const Block& b) { return o < b.first; });
    return uint32_t(it - blocks.begin()) - 1;
}

bool Graph::behind_call(const Code& code, uint32_t offset) const {
    if (offset <= start || here[(offset - start) / 4] == 2 || !reaches(int64_t(offset) - 4)) return false;
    const Flow f = code.flow(int64_t(offset) - 4);
    return f == Flow::Call || f == Flow::CallBy || (code.word(int64_t(offset) - 4) & 0xFFE0001F) == 0xD4000001;
}

Graph walk(const Module& module, uint32_t start, uint32_t limit, const std::set<uint32_t>& roots, const Targets& targets) {
    Graph g;
    g.start = g.end = start;
    const Code::Region* const region = module.code.region(start);
    if (!region) return g;
    limit = std::min(limit, region->end);
    const uint32_t* const words = region->words.data() + (start - region->begin) / 4;
    const Flow* const flows = region->flows.data() + (start - region->begin) / 4;
    std::vector<uint32_t> wanted;                                       // where runs begin, as numbers of words from start
    const auto go = [&](int64_t to) {
        if (to < int64_t(start) || to >= int64_t(limit)) { g.leaves.insert(to); return; }
        const size_t k = size_t(to - start) / 4;
        if (k >= g.here.size()) g.here.resize(k + 1, 0);
        if (!g.here[k]) wanted.push_back(uint32_t(k));
        g.here[k] = 2;
    };
    const auto each_target = [&](uint32_t offset, const auto& f) { if (const auto it = targets.find(offset); it != targets.end()) for (const uint32_t t : it->second) f(t); };
    go(start);
    for (auto it = roots.lower_bound(start); it != roots.end() && *it < limit; ++it) go(*it);
    while (!wanted.empty()) {
        size_t k = wanted.back();
        wanted.pop_back();
        for (;;) {
            const uint32_t offset = start + uint32_t(k * 4);
            bool on = false;
            switch (flows[k]) {
                case Flow::Next: case Flow::CallBy: on = true; break;
                case Flow::Call: {
                    g.calls.push_back(offset);
                    const int64_t to = branch_target(offset, words[k]);
                    if (module.marked(to, Module::Silent) || (to >= 0 && module.options.no_return.count(uint64_t(to)))) break;
                    if (module.marked(to, Module::OverWord)) { g.over_word.push_back(offset); go(int64_t(offset) + 8); }
                    else on = true;
                    break;
                }
                case Flow::Branch: go(branch_target(offset, words[k])); break;
                case Flow::Either: go(branch_target(offset, words[k])); go(int64_t(offset) + 4); break;
                case Flow::Jump: g.jumps.push_back(offset); each_target(offset, go); break;
                case Flow::Return: g.returns.push_back(offset); break;
                case Flow::Stop: g.stops.push_back(offset); break;
                case Flow::Bad: g.bad.push_back(offset); break;
                case Flow::Data: case Flow::None: g.data.push_back(offset); break;
            }
            if (!on) break;
            ++k;
            if (start + k * 4 >= limit) { g.falls = true; break; }
            if (k >= g.here.size()) g.here.resize(k + 1, 0);
            if (g.here[k]) { g.here[k] = 2; break; }                    // where a run falls into another, that one began
            g.here[k] = 1;
        }
    }
    g.end = start + uint32_t(g.here.size() * 4);
    for (auto* const list : {&g.calls, &g.jumps, &g.returns, &g.over_word, &g.bad, &g.data, &g.stops}) std::sort(list->begin(), list->end());

    // ---- blocks
    for (size_t k = 0; k < g.here.size();) {
        if (!g.here[k]) { ++k; continue; }
        Graph::Block b;
        b.first = start + uint32_t(k * 4);
        for (;; ++k) {
            const Flow f = flows[k];
            const bool over = f == Flow::Call && std::binary_search(g.over_word.begin(), g.over_word.end(), start + uint32_t(k * 4));
            const bool ends = f != Flow::Next && f != Flow::Call && f != Flow::CallBy;
            if (ends || over || k + 1 >= g.here.size() || g.here[k + 1] != 1) break;
        }
        b.last = start + uint32_t(k * 4);
        ++k;
        g.blocks.push_back(std::move(b));
    }
    for (uint32_t n = 0; n < g.blocks.size(); ++n) {
        const uint32_t last = g.blocks[n].last;
        const size_t k = (last - start) / 4;
        const auto to = [&](int64_t offset, Graph::Way way) { if (offset >= int64_t(start) && offset < int64_t(limit) && g.reaches(offset)) g.blocks[g.block_of(uint32_t(offset))].in.push_back({n, way}); };
        const int64_t next = int64_t(last) + 4;
        switch (flows[k]) {
            case Flow::Branch: to(branch_target(last, words[k]), Graph::Always); break;
            case Flow::Either: {
                const int64_t taken = branch_target(last, words[k]);
                if (taken == next) { to(next, Graph::Always); break; }
                to(taken, Graph::Taken);
                to(next, Graph::NotTaken);
                break;
            }
            case Flow::Jump: each_target(last, [&](uint32_t t) { to(t, Graph::Always); }); break;
            case Flow::Call: {
                const int64_t callee = branch_target(last, words[k]);
                if (module.marked(callee, Module::Silent) || (callee >= 0 && module.options.no_return.count(uint64_t(callee)))) break;
                to(module.marked(callee, Module::OverWord) ? next + 4 : next, Graph::Always);
                break;
            }
            case Flow::Next: case Flow::CallBy: to(next, Graph::Always); break;
            default: break;
        }
    }
    if (g.blocks.empty()) return g;
    g.blocks[0].entered = true;                                         // the entry is the lowest of them
    for (auto it = roots.lower_bound(start); it != roots.end() && *it < limit; ++it) if (g.reaches(*it)) g.blocks[g.block_of(*it)].entered = true;
    return g;
}

}  // namespace nue::legacy::arm::tool::a64::find
