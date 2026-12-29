// Functions that call or go to one another in a circle. Only such calls can go deeper and deeper without coming back, so only they look at how much of the host's stack is left
// (SPU_CALL_DEEP). Tarjan's algorithm, with a stack of its own: the chain may be as long as the program has functions.
#include "analyse/analysis.hpp"
#include "analyse/flow.hpp"

#include <algorithm>

namespace nue::legacy::cell_spu::tool {
namespace {
struct Node {
    std::vector<size_t> to;
    uint32_t number = 0, lowest = 0;                // in the order in which they were met, from 1
    bool open = false;
};
}  // namespace

void find_circles(Unit& u) {
    std::vector<Function*> functions;
    std::map<uint32_t, size_t> index;
    for (auto& [start, f] : u.functions) index[start] = functions.size(), functions.push_back(&f);
    std::vector<Node> nodes(functions.size());
    for (size_t n = 0; n < nodes.size(); ++n) {
        std::set<size_t> to;
        const auto add = [&](uint32_t place) { if (const Function* f = u.function_of(place)) to.insert(index.at(f->start)); };
        for (const uint32_t at : functions[n]->code) {
            const isa::Insn i = u.insn(at);
            if (has_target(flow(u, i, at)) && !leads_away(u, i, at)) add(isa::target(i, at));
            if (const auto t = u.targets.find(at); t != u.targets.end()) for (const uint32_t place : t->second) add(place);
            each_way(u, at, i, [&](uint32_t place) { if (u.owner[place / 4] != functions[n]->start) add(place); });
        }
        nodes[n].to.assign(to.begin(), to.end());
    }

    struct Step { size_t node, next; };
    std::vector<Step> way;
    std::vector<size_t> open;
    uint32_t met = 0, circles = 0;
    for (size_t first = 0; first < nodes.size(); ++first) {
        if (nodes[first].number) continue;
        way.push_back({first, 0});
        while (!way.empty()) {
            const size_t at = way.back().node;
            Node& node = nodes[at];
            if (!node.number) {
                node.number = node.lowest = ++met;
                node.open = true;
                open.push_back(at);
            }
            if (way.back().next < node.to.size()) {
                const size_t to = node.to[way.back().next++];
                if (!nodes[to].number) way.push_back({to, 0});
                else if (nodes[to].open) node.lowest = std::min(node.lowest, nodes[to].number);
                continue;
            }
            way.pop_back();
            if (!way.empty()) nodes[way.back().node].lowest = std::min(nodes[way.back().node].lowest, node.lowest);
            if (node.lowest != node.number) continue;
            ++circles;
            for (bool more = true; more; ) {
                const size_t member = open.back();
                open.pop_back();
                nodes[member].open = false;
                functions[member]->circle = circles;
                more = member != at;
            }
        }
    }
}

}  // namespace nue::legacy::cell_spu::tool
