// A switch of an SPU program loads a word from a table and goes there. The table lies behind the branch or among the constants, and holds addresses, or distances from a place that
// the code knows: from the table as a rule. Its length is written nowhere. It ends where a word is no place with code, and where the code of its first case begins.
#include "analyse/tables.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::cell_spu::tool {
namespace {
constexpr uint32_t kFewest = 3;                     // entries, when nothing but their looks says that these words are a table
constexpr uint32_t kMost = 4096;

void set_targets(Unit& u, Explorer& x, uint32_t branch, std::vector<uint32_t> labels) {
    for (const uint32_t to : labels) x.follow(to, false);
    std::sort(labels.begin(), labels.end());
    labels.erase(std::unique(labels.begin(), labels.end()), labels.end());
    u.targets[branch] = std::move(labels);
}
void mark_table(Unit& u, uint32_t address, uint32_t step, size_t entries) { for (size_t n = 0; n < entries; ++n) u.tables.set(((address + uint32_t(n) * step) & kCodeMask) / 4); }

bool may_be_label(const Unit& u, uint32_t to) { return to < kLocalStore && u.program.holds(to); }

// Words behind a branch that nothing else is known about.
std::vector<uint32_t> behind(const Unit& u, Explorer& x, uint32_t branch) {
    const uint32_t table = next(branch);
    for (const uint32_t base : {0u, table}) {
        bool good = true;
        for (uint32_t at = table; good && at < table + kFewest * 4; at += 4) good = u.program.holds(at) && may_be_label(u, u.program.word(at) + base);
        if (!good) continue;
        std::vector<uint32_t> labels = read_labels(u, x, branch, table, base, 4, kMost);
        if (labels.size() >= kFewest) return labels;
    }
    return {};
}
}  // namespace

std::vector<uint32_t> read_labels(const Unit& u, Explorer& x, uint32_t branch, uint32_t table, uint32_t base, uint32_t step, uint32_t most) {
    std::vector<uint32_t> labels;
    uint32_t first = kLocalStore;                   // the lowest label behind the table's beginning
    for (uint32_t at = table; labels.size() < most && at < first && u.program.holds(at) && !u.code[at / 4]; at += step) {
        const uint32_t to = u.program.word(at) + base;
        if (!base && !to) break;                                                    // zeros between functions, and not a table that leads to address 0
        if (!may_be_label(u, to) || to == branch || (to >= table && to <= at)) break;
        if (!x.attempt(to) || u.code[at / 4]) break;                               // the second: the table's own words would be its code
        if (to > table) first = std::min(first, to);
        labels.push_back(to);
    }
    return labels;
}

bool find_targets(Unit& u, Explorer& x, const Flows& flows) {
    struct Found { uint32_t branch; Value value; Flow flow; };
    std::vector<Found> all;
    flows.each([&](uint32_t at, const isa::Insn& n, const Values& before) {
        const Flow f = flow(u, n, at);
        if (through_register(f) && (!u.targets.contains(at) || x.lone(at))) all.push_back({at, before[n.ra], f});
    });
    bool added = false;
    for (const Found& found : all) {
        const bool call = is_call(found.flow), lone = x.lone(found.branch);
        if (const std::optional<uint32_t> to = number_of(u, found.value)) {
            const uint32_t place = *to & kCodeMask;                                 // the processor drops the other bits
            if (*to >= kLocalStore || !u.program.holds(place) || !x.attempt(place)) continue;
            if (lone && u.targets.at(found.branch).front() == place) continue;
            if (call) x.function(place);
            if (lone) x.no_longer_lone(found.branch), set_targets(u, x, found.branch, {u.targets.at(found.branch).front(), place});
            else u.targets[found.branch] = {place}, x.now_lone(found.branch);
            added = true;
            continue;
        }
        std::vector<uint32_t> labels;
        uint32_t table = next(found.branch), step = 4;
        if (found.value.kind == Value::Entry && found.value.number % 4 == 0 && found.value.step) {
            table = found.value.number, step = found.value.step;
            for (const uint32_t base : {found.value.base, found.value.number}) {
                labels = read_labels(u, x, found.branch, found.value.number, base, found.value.step, kMost);
                if (!labels.empty()) break;
            }
        }
        if (labels.empty() && found.flow == Flow::Register) labels = behind(u, x, found.branch), table = next(found.branch), step = 4;
        if (labels.empty() && !lone) continue;
        mark_table(u, table, step, labels.size());
        if (call) for (const uint32_t to : labels) x.function(to);
        // The number was the first of several: the switch is in a loop, and the first time round its index is known.
        if (lone) {
            if (labels.empty()) x.leads_on(found.branch);
            labels.push_back(u.targets.at(found.branch).front());
            x.no_longer_lone(found.branch);
        }
        set_targets(u, x, found.branch, std::move(labels));
        added = true;
    }
    return added;
}

void take_tables(Unit& u, Explorer& x) {
    for (const auto& [branch, t] : u.options.tables) {
        char text[96];
        std::vector<uint32_t> labels = t.labels;
        for (uint32_t n = 0; n < t.count; ++n) {
            const uint32_t at = t.address + n * 4;
            if (!u.program.holds(at)) break;
            labels.push_back((u.program.word(at) + t.base) & kCodeMask);
        }
        if (!u.program.holds(branch) || !through_register(flow(u, u.insn(branch), branch))) {
            std::snprintf(text, sizeof text, "%05X: [[table]] is for a branch to a register, and there is none", unsigned(branch));
            u.problems.push_back(text);
            continue;
        }
        const bool call = is_call(flow(u, u.insn(branch), branch));
        std::vector<uint32_t> good;
        for (const uint32_t to : labels) {
            if (u.program.holds(to)) { good.push_back(to); continue; }
            std::snprintf(text, sizeof text, "%05X: [[table]] leads to %05X, where the program has no code", unsigned(branch), unsigned(to));
            u.problems.push_back(text);
        }
        if (good.empty()) continue;
        mark_table(u, t.address, 4, t.count);
        for (const uint32_t to : good) {
            x.follow(to, true);
            if (call) x.function(to);
        }
        set_targets(u, x, branch, std::move(good));
    }
}

}  // namespace nue::legacy::cell_spu::tool
