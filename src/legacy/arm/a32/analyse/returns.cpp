// Who comes back from a call, and where the guest comes back to although nobody called there: functions that never return, setjmp and what else returns twice, and Thumb
// "functions" that are parts of their callers because a branch was too long for anything but bl.
#include "a32/analyse/find.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {

// Everything that returns, or goes where nobody knows, comes back; so does what ends in a jump to such a function. What is left loops for ever or ends in calls of the
// same kind: compilers leave out what would stand behind a call of those, and there are literals in its place.
bool Finder::learn_returns() {
    std::set<uint32_t> back;
    std::vector<uint32_t> ahead;
    std::unordered_map<uint32_t, std::vector<uint32_t>> ends_in;        // by key: who jumps there
    for (const auto& [key, w] : functions_) {
        bool returns = w.exits || (w.away && w.saves_link);             // a switch of threads: whoever switches back comes back to its caller
        for (const Trouble& t : w.troubles) returns |= t.evidence();    // nothing certain about this one
        for (uint32_t to : w.tails) {
            if (const auto middle = known_.middles.find(to); middle != known_.middles.end()) to = middle->second;
            if (known_.entries.count(to)) ends_in[to].push_back(key);
            else returns = true;
        }
        if (returns && back.insert(key).second) ahead.push_back(key);
    }
    while (!ahead.empty()) {
        const uint32_t key = ahead.back();
        ahead.pop_back();
        if (const auto from = ends_in.find(key); from != ends_in.end()) for (const uint32_t f : from->second) if (back.insert(f).second) ahead.push_back(f);
    }
    std::unordered_set<uint32_t> now;
    for (const uint64_t key : unit_.options.no_return) now.insert(uint32_t(key));
    for (const auto& [key, w] : functions_) if (!back.count(key)) now.insert(key);
    std::vector<uint32_t> changed;
    for (const uint32_t key : now) if (!known_.no_return.count(key)) changed.push_back(key);
    for (const uint32_t key : known_.no_return) if (!now.count(key)) changed.push_back(key);
    known_.no_return = std::move(now);
    for (const uint32_t key : changed) again_all(users(key));
    return !dirty_.empty();
}

// Only calls and branches of Thumb code lead there, and every way out takes the address that the caller of the caller left on the stack.
bool Finder::learn_frames() {
    std::vector<uint32_t> found;
    for (const auto& [key, w] : functions_) {
        if (!(key & 1) || !w.by_frame || w.by_link || !w.tails.empty() || !w.unknown.empty() || roots_.count(key) || known_.in_frames.count(key)) continue;
        const std::set<uint32_t> callers = users(key);
        const bool thumb = std::all_of(callers.begin(), callers.end(), [](uint32_t f) { return (f & 1) != 0; });
        if (thumb && !callers.empty() && !callers.count(key)) found.push_back(key);
    }
    for (const uint32_t key : found) {
        known_.in_frames.insert(key);
        known_.entries.erase(key);
        dirty_.erase(key);
        const std::set<uint32_t> callers = users(key);
        forget(key);
        again_all(callers);
    }
    return !dirty_.empty();
}

// setjmp, and the save of a thread's registers: they store the address that they were called from and the stack pointer somewhere beside the stack. Whoever loads them
// comes back to the instruction behind the call. A function that ends in such a one returns twice as well.
std::set<uint32_t> Finder::returns_twice() const {
    std::set<uint32_t> twice;
    std::vector<uint32_t> ahead;
    for (const auto& [key, w] : functions_) if (w.saves_link && w.saves_stack && twice.insert(key).second) ahead.push_back(key);
    while (!ahead.empty()) {
        const uint32_t key = ahead.back();
        ahead.pop_back();
        for (const uint32_t f : users(key)) if (const auto w = functions_.find(f); w != functions_.end() && w->second.tails.count(key) && twice.insert(f).second) ahead.push_back(f);
    }
    return twice;
}

// The places that the options name: code there, also where no other way leads, and an entry of the table.
void Finder::land() {
    for (const uint64_t place : unit_.options.landing_points) {
        const uint32_t key = uint32_t(place);
        if (known_.entries.count(key) || known_.middles.count(key)) continue;
        const std::vector<uint32_t> owners = cover_.of(key);
        uint32_t owner = kUnknown;
        if (!owners.empty()) owner = owners.front();
        else for (auto f = functions_.lower_bound(key); f != functions_.begin();) if (--f, (f->first & 1) == (key & 1)) { owner = f->first; break; }    // the function before it
        if (owner == kUnknown || !image_.code(key & ~1u)) { unit_.problem("landing_points: {:08X} is in no function of this program", key); continue; }
        known_.ways_in[owner].insert(key);
        again(owner);
    }
}

void Finder::add_landings(CodeFunction& f, const std::set<uint32_t>& twice) const {
    const Landings which = unit_.options.landings;
    std::erase_if(f.landings, [&](uint32_t key) { return !f.code.count(key & ~1u) || key == f.key; });
    if (which == Landings::None) return;
    const auto land = [&](uint32_t key) { if (key != f.key && (key & 1) == (f.key & 1) && f.code.count(key & ~1u)) f.landings.insert(key); };
    for (const auto& [pc, site] : f.sites) {
        if (site.way != Way::Call) continue;
        uint32_t to = site.target;
        if (const CodeFunction* const callee = to == kUnknown ? nullptr : find(to); callee && callee->through >= 0) to = kUnknown;
        if (which == Landings::All || (to != kUnknown && twice.count(to))) land(site.back);
    }
    if (which == Landings::All) for (const auto& [pc, i] : f.code) if (i.op == Op::Svc) land(i.end() | uint32_t(i.thumb));
}

}  // namespace nue::legacy::arm::tool::a32
