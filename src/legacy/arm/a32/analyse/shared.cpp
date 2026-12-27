// Code that belongs to several functions: hand-written code and size optimisation let functions end in the same instructions, and jump into each other's middle. A short tail
// is copied into each of them. A long one becomes a function of its own, if the rest of its owner can do without it; if it cannot, because a loop goes through the place,
// the others go there through the table of functions: the place is a landing of its owner.
#include "a32/analyse/find.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
constexpr size_t kCopied = 64;                  // instructions that every function may have a copy of

std::unordered_set<uint32_t> reach(const Walked& w, std::vector<uint32_t> ahead, uint32_t without = kUnknown) {
    std::unordered_set<uint32_t> seen;
    std::vector<uint32_t> next;
    while (!ahead.empty()) {
        const uint32_t pc = ahead.back();
        ahead.pop_back();
        const auto i = w.function.code.find(pc);
        if (pc == without || i == w.function.code.end() || !seen.insert(pc).second) continue;
        next.clear();
        w.next(i->second, next);
        ahead.insert(ahead.end(), next.begin(), next.end());
    }
    return seen;
}
}  // namespace

bool Finder::share() {
    // Which function a place stands in: the last one of its owners that begins before it.
    const auto owner_of = [&](uint32_t key) {
        const std::vector<uint32_t> owners = cover_.of(key);
        uint32_t owner = owners.front();
        for (const uint32_t f : owners) if (f <= key) owner = f;
        return owner;
    };
    std::map<uint32_t, uint32_t> joins;                                 // where a function comes into the code of another one, and which function that does
    std::vector<uint32_t> next;
    for (const auto& [key, w] : functions_) {
        const uint32_t state = key & 1;
        size_t shared = 0;
        for (const auto& [pc, i] : w.function.code) shared += cover_.shared(pc | state);
        if (shared <= kCopied) continue;
        for (const auto& [pc, i] : w.function.code) {
            if (cover_.shared(pc | state)) continue;
            next.clear();
            w.next(i, next);
            for (const uint32_t to : next) if (cover_.shared(to | state) && owner_of(to | state) != key) joins.emplace(to | state, key);
        }
    }
    bool changed = false;
    for (const auto& [join, from] : joins) {
        const uint32_t place = join & ~1u, owner = owner_of(join);
        if (known_.entries.count(join) || known_.middles.count(join)) continue;
        const std::unordered_set<uint32_t> tail = reach(functions_.at(from), {place});
        const size_t common = size_t(std::count_if(tail.begin(), tail.end(), [&](uint32_t pc) { return cover_.shared(pc | (join & 1)); }));
        if (common <= kCopied) continue;
        const Walked& w = functions_.at(owner);
        std::vector<uint32_t> starts{owner & ~1u};
        for (const uint32_t key : w.function.landings) starts.push_back(key & ~1u);
        const std::unordered_set<uint32_t> rest = reach(w, starts, place);
        const size_t both = size_t(std::count_if(rest.begin(), rest.end(), [&](uint32_t pc) { return tail.count(pc) != 0; }));
        if (both <= kCopied) {
            unit_.note("{:08X}: the {} instructions from here on are the end of more than one function: a function of its own", join, common);
            want(join);
        } else {
            unit_.note("{:08X}: {:08X} jumps into the middle of {:08X}: a landing there", join, from, owner);
            enter_middle(join, owner);
        }
        ++count_.shared;
        changed = true;
    }
    return changed;
}

}  // namespace nue::legacy::arm::tool::a32
