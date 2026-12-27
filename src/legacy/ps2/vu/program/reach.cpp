// Which instructions a program can come to (ps2/vu/reach.hpp): the loop of flow.cpp without executing anything, along both ways of every branch.
#include "nue_legacy/ps2/vu/reach.hpp"

#include "nue_legacy/ps2/vu/decode.hpp"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace nue::legacy::ps2::vu {

namespace {

// This instruction is executed, then the one at `after`. Two slots follow each other when a branch stands in the slot of another, so a place alone does not say what comes next.
struct Place {
    uint32_t at, after;
    bool last;                                                   // the program ends with it
    uint64_t key() const { return uint64_t(at) << 33 | uint64_t(after) << 1 | (last ? 1 : 0); }
};

}  // namespace

Reach reachable(std::span<const uint8_t> code, uint32_t start) {
    const uint32_t size = uint32_t(code.size()), mask = size - 1;
    start &= mask & ~7u;
    std::unordered_set<uint64_t> seen;
    std::vector<Place> open = {{start, (start + 8) & mask, false}};
    uint32_t lowest = start, highest = start;
    bool jumps = false, links = false;
    while (!open.empty()) {
        const Place p = open.back();
        open.pop_back();
        if (!seen.insert(p.key()).second) continue;
        lowest = std::min(lowest, p.at);
        highest = std::max(highest, p.at);
        if (p.last) continue;
        const Instruction i = decode(code.data() + p.at);
        const uint32_t on = (p.after + 8) & mask;
        if (i.lower == Lower::jalr) return {0, size, true};
        if (i.lower == Lower::jr) {
            jumps = true;
            open.push_back({p.after, on, true});                 // its slot, and no further: where it goes is among the returns below
            continue;
        }
        if (i.lower == Lower::bal) {
            links = true;
            open.push_back({on, (on + 8) & mask, false});        // where a return comes back to
        }
        const uint32_t target = is_branch(i.lower) ? branch_target(i, p.at, size) : on;
        open.push_back({p.after, target, i.end});
        if (is_conditional(i.lower)) open.push_back({p.after, on, i.end});
    }
    if (jumps && !links) return {0, size, true};
    return {lowest, highest + 8 - lowest, false};
}

}  // namespace nue::legacy::ps2::vu
