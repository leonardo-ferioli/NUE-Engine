#include "a64/analyse/examine.hpp"
#include "a64/analyse/effect.hpp"
#include "a64/analyse/spins.hpp"

#include <algorithm>
#include <array>

namespace nue::legacy::arm::tool::a64::find {
namespace {

// Addresses that the code makes (adr; adrp and add), and what it does with those of its own.
void addresses_of(const Module& module, const Task& task, const Graph& graph, Found& out) {
    std::array<int64_t, 32> known{};                                    // -1: no address
    std::array<bool, 32> whole{};                                       // not only the page
    const auto forget = [&](uint32_t r) { known[r] = -1; whole[r] = false; };
    const auto made = [&](uint32_t r, int64_t address) {
        known[r] = address;
        whole[r] = true;
        if (!module.code.runs(address) || address == int64_t(task.start) || graph.reaches(address)) return;
        if (task.sized && address > int64_t(task.start) && address < int64_t(task.limit)) return;
        out.addresses.push_back(uint32_t(address));
    };
    for (const Graph::Block& b : graph.blocks) {
        known.fill(-1);
        whole.fill(false);
        for (uint32_t o = b.first; o <= b.last; o += 4) {
            const uint32_t w = module.code.word(o), d = w & 31, n = w >> 5 & 31;
            if ((w & 0x1F000000) == 0x10000000) {
                const int64_t by = int64_t(extended((w >> 5 & 0x7FFFF) << 2 | (w >> 29 & 3), 21));
                if (d == 31) continue;
                if (w >> 31) { known[d] = int64_t(o & ~0xFFFu) + by * 4096; whole[d] = false; }
                else made(d, int64_t(o) + by);
                continue;
            }
            if ((w & 0xFFC00000) == 0x91000000 && n != 31 && d != 31 && known[n] >= 0 && !whole[n]) { made(d, known[n] + (w >> 10 & 0xFFF)); continue; }
            if ((w & 0xFFE0FFE0) == 0xAA0003E0 && d != 31) {
                const uint32_t m = w >> 16 & 31;
                if (m == 31) forget(d);
                else { known[d] = known[m]; whole[d] = whole[m]; }
                continue;
            }
            const Effect e = effect(w);
            if (e.memory == Effect::Store && !e.vector) for (const uint32_t r : {uint32_t(e.first), uint32_t(e.second)}) {
                if (r == 31 || !whole[r] || known[r] <= int64_t(task.start) || !module.code.runs(known[r])) continue;
                if (graph.reaches(known[r]) || (task.sized && known[r] < int64_t(task.limit))) out.own.insert(uint32_t(known[r]));
            }
            if (e.memory == Effect::Load && e.literal && module.code.has(int64_t(o) + e.offset)) out.constants.emplace_back(uint32_t(int64_t(o) + e.offset), e.bytes);
            for (uint32_t r = 0; r < 32; ++r) if (e.writes >> r & 1) forget(r);
        }
    }
    std::sort(out.addresses.begin(), out.addresses.end());
    out.addresses.erase(std::unique(out.addresses.begin(), out.addresses.end()), out.addresses.end());
}

// adrp x16; add x16; br x16, or a single b: what a linker writes for a place that is too far, and a compiler for a function that only calls another.
int64_t only_goes(const Module& module, const Graph& graph) {
    if (graph.falls || graph.blocks.size() != 1 || graph.leaves.size() != 1 || graph.blocks[0].last - graph.start > 12) return -1;
    for (uint32_t o = graph.start; o < graph.blocks[0].last; o += 4) {
        const uint32_t w = module.code.word(o);
        if ((w & 0x1F000000) != 0x10000000 && (w & 0xFFC00000) != 0x91000000 && (w & 0xFFFFF01F) != 0xD503201F) return -1;
    }
    return *graph.leaves.begin();
}

}  // namespace

Found examine(const Module& module, const Task& task, Pool& pool) {
    Found out;
    out.start = task.start;
    out.limit = task.limit;
    std::set<uint32_t> roots = task.roots;
    Graph graph;
    for (int round = 0;; ++round) {
        out.tables = resolve_jumps(module, graph, task.start, task.limit, roots, task.told, task.pads, pool);
        out.addresses.clear();
        out.constants.clear();
        out.own.clear();
        addresses_of(module, task, graph, out);
        bool grown = false;
        for (const uint32_t o : out.own) if (!graph.reaches(o)) grown = roots.insert(o).second || grown;
        if (!grown || round == 4) break;
    }
    out.returns = returns_of(module.code, graph);
    out.spins = spins_of(module.code, graph);
    out.end = graph.end;
    out.calls = std::move(graph.calls);
    out.over_word = std::move(graph.over_word);
    out.jumps = std::move(graph.jumps);
    out.data = std::move(graph.data);
    if (graph.falls) {
        // A compiler that ends a function with a call knows that nobody comes back from it. What follows is another function, or padding.
        const Flow last = module.code.flow(int64_t(task.limit) - 4);
        out.falls = !(task.sized && (last == Flow::Call || last == Flow::CallBy));
        if (out.falls) graph.leaves.insert(task.limit);
    }
    out.leaves.assign(graph.leaves.begin(), graph.leaves.end());
    for (const uint32_t o : graph.bad) out.bad.push_back({o, graph.behind_call(module.code, o)});
    for (const uint32_t o : graph.stops) if (!module.code.word(o)) out.bad.push_back({o, graph.behind_call(module.code, o)});
    for (const Graph::Block& b : graph.blocks) {
        if (roots.count(b.first) || std::any_of(b.in.begin(), b.in.end(), [&](const Graph::In& i) { return i.way == Graph::Taken || (i.way == Graph::Always && graph.blocks[i.block].last + 4 != b.first); }))
            out.labels.insert(b.first);
        if (module.code.flow(b.last) == Flow::Branch) if (const int64_t to = branch_target(b.last, module.code.word(b.last)); to <= int64_t(b.last) && graph.reaches(to)) out.turns = true;
        out.words += (b.last - b.first) / 4 + 1;
        if (!out.runs.empty() && out.runs.back().second == b.first) out.runs.back().second = b.last + 4;
        else out.runs.emplace_back(b.first, b.last + 4);
    }
    for (const Read& r : out.tables.read) if (r.address >= kImage && module.code.region(int64_t(r.address - kImage))) out.constants.emplace_back(uint32_t(r.address - kImage), r.bytes);
    std::sort(out.constants.begin(), out.constants.end());
    out.constants.erase(std::unique(out.constants.begin(), out.constants.end()), out.constants.end());
    out.through = only_goes(module, graph);
    return out;
}

}  // namespace nue::legacy::arm::tool::a64::find
