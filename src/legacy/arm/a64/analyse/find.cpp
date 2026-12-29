#include "a64/analyse/find.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {

// How far each function may go:
//   - one with a size ends there, whoever begins inside it;
//   - one without ends where the next one begins that something calls or names;
//   - one that begins inside another (a branch or a call into its middle) is a part: from there to the next part or to the end of the other. Code that a function shares with
//     its parts is there twice, and not more often.
// A place where code of others only jumps to is a function of its own when it lies in no function.
std::vector<uint32_t> Finder::plan() {
    uint32_t next = ~0u, next_hard = ~0u;
    for (auto it = starts_.rbegin(); it != starts_.rend(); ++it) {
        it->second.next = next;
        it->second.next_hard = next_hard;
        next = it->first;
        if (it->second.hard || it->second.size) next_hard = it->first;
    }
    struct Outer { uint32_t start = 0, end = 0; bool waits = false; } sized, walked;            // waits: it is looked at now, and nobody knows its end before
    std::vector<uint32_t> work;
    hardened_ = false;
    for (auto& [offset, s] : starts_) {
        const uint32_t last = module_.code.region(offset)->end;
        const Outer* outer = nullptr;
        if (!s.size && offset < sized.end) outer = &sized;
        else if (!s.size && !s.hard && offset < walked.end) outer = &walked;
        if (outer && outer->waits) continue;
        if (s.size) s.limit = uint32_t(std::min<uint64_t>(last, uint64_t(offset) + s.size));
        else if (outer) s.limit = std::min(s.next, outer->end);
        else {
            if (!s.hard) s.hard = hardened_ = true;
            s.limit = std::min(last, s.next_hard);
        }
        if (s.part != (outer != nullptr) || (outer && s.outer != outer->start)) s.again = true;
        s.part = outer != nullptr;
        s.outer = outer ? outer->start : 0;
        const bool look = !s.found || s.again || s.found->limit != s.limit;
        if (look) work.push_back(offset);
        if (s.size) { if (s.limit > sized.end) sized = {offset, s.limit, look}; }
        else if (!outer) walked = {offset, look ? s.limit : s.found->end, look};
    }
    return work;
}

Task Finder::task(uint32_t offset, const Start& s) const {
    Task t;
    t.start = offset;
    t.limit = s.limit;
    t.sized = s.size != 0;
    const auto inside = [&](uint64_t o) { return o > offset && o < s.limit; };
    if (const auto p = module_.pads.find(s.part ? s.outer : offset); p != module_.pads.end()) for (const Pad& pad : p->second) if (inside(pad.at)) { t.pads.push_back(pad); t.roots.insert(pad.at); }
    for (auto it = unit_.options.landing_points.lower_bound(offset); it != unit_.options.landing_points.end() && *it < s.limit; ++it) if (!(*it & 3)) t.roots.insert(uint32_t(*it));
    if (s.part) if (const auto it = starts_.find(s.outer); it != starts_.end() && it->second.found) {
        const Targets& of = it->second.found->tables.targets;
        for (auto j = of.lower_bound(offset); j != of.end() && j->first < s.limit; ++j) t.told.insert(*j);
    }
    for (auto it = unit_.options.switches.lower_bound(offset); it != unit_.options.switches.end() && it->first < s.limit; ++it) {
        std::set<uint32_t>& to = t.told[uint32_t(it->first)];
        to.clear();
        for (const uint64_t o : it->second) if (module_.code.runs(int64_t(o))) to.insert(uint32_t(o));
    }
    return t;
}

// Is this a function? Everything in it has to be an instruction, and its ways have to lead somewhere. strict: for a place that nothing points to. Data is full of words that
// happen to be instructions; that they end in a return, in a branch to exactly the beginning of a function, or in one back to where they were, does not happen.
bool Finder::plausible(const Found& f, bool strict) const {
    if (!f.data.empty() || std::any_of(f.bad.begin(), f.bad.end(), [](const Found::Word& w) { return !w.behind_call; })) return false;
    for (const uint32_t c : f.calls) if (!module_.code.runs(branch_target(c, module_.code.word(c)))) return false;
    for (const int64_t t : f.leaves) if (!module_.code.runs(t) || (strict && !starts_.count(uint32_t(t)) && !module_.marked(t, Module::Reached))) return false;
    if (!strict) return true;
    return f.bad.empty() && f.tables.unresolved.empty() && (f.returns.comes_back || f.returns.goes || f.turns || !f.jumps.empty() || f.leaves.size() > size_t(f.falls));
}

void Finder::take(uint32_t offset, Found found) {
    const auto it = starts_.find(offset);
    Start& s = it->second;
    s.again = false;
    if (s.guess && !plausible(found, false)) {                          // sweep() takes it back, unless
        for (const uint32_t c : found.calls) if (const int64_t t = branch_target(c, module_.code.word(c)); module_.code.runs(t)) add(uint32_t(t), 0, false, true);
        s.found = std::make_unique<Found>(std::move(found));            // what is wrong stands behind a call of something that does not come back, and nobody knew yet
        return;
    }
    if (!s.found || s.found->tables.targets != found.tables.targets)    // its parts have the same jumps
        for (auto p = std::next(it); p != starts_.end() && p->first < found.limit; ++p) if (p->second.part && p->second.outer == offset) p->second.again = true;
    s.found = std::make_unique<Found>(std::move(found));
    const Found& f = *s.found;
    for (const uint32_t c : f.calls) if (const int64_t t = branch_target(c, module_.code.word(c)); module_.code.runs(t)) add(uint32_t(t), 0, true, s.guess);
    for (const int64_t t : f.leaves) if (module_.code.runs(t)) add(uint32_t(t), 0, false, s.guess);
}

// A function that no way out of comes back to its caller, by its own code or by that of the functions that it leaves for. It ends its callers' code behind the call.
bool Finder::behave() {
    std::vector<uint32_t> news;
    const auto silent = [&](const Found& f) {
        if (f.returns.comes_back || f.returns.saves || !f.bad.empty() || !f.data.empty() || !f.tables.unresolved.empty()) return false;
        for (const uint32_t j : f.jumps) if (!f.tables.targets.count(j) && !f.returns.ways.count(j)) return false;         // through a pointer: who knows
        return std::all_of(f.leaves.begin(), f.leaves.end(), [&](int64_t t) { return module_.marked(t, Module::Silent); });
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto& [offset, s] : starts_) {
            if (!s.found || module_.marked(offset, Module::Silent) || !silent(*s.found)) continue;
            module_.mark(offset, Module::Silent);
            news.push_back(offset);
            changed = true;
        }
    }
    for (const auto& [offset, s] : starts_) if (s.found && s.found->returns.over_word && !module_.marked(offset, Module::OverWord)) { module_.mark(offset, Module::OverWord); news.push_back(offset); }
    if (news.empty()) return false;
    std::sort(news.begin(), news.end());
    bool again = false;
    for (auto& [offset, s] : starts_) {
        if (!s.found || s.again) continue;
        s.again = std::any_of(s.found->calls.begin(), s.found->calls.end(), [&](uint32_t c) { return std::binary_search(news.begin(), news.end(), branch_target(c, module_.code.word(c))); });
        again = again || s.again;
    }
    return again;
}

// As long as nobody knows that a function does not come back, code goes on behind calls of it, into data or whatever stands there, and makes functions out of what that seems to
// call. So when nothing changes any more, everything is asked again who leads to it: first from what is certain, then from the guesses.
bool Finder::sweep() {
    if (++sweeps_ > 200) return false;
    for (auto& [offset, s] : starts_) s.wanted = false;
    bool changed = false;
    std::vector<uint32_t> wanted;
    for (const bool sure : {true, false}) {
        const auto go = [&](int64_t t, bool hard) {
            if (!module_.code.runs(t)) return;
            auto it = starts_.find(uint32_t(t));
            if (it == starts_.end()) {                                  // a guess that was wrong, and now something certain goes there
                if (!sure) return;
                changed = add(uint32_t(t), 0, hard, false) || changed;
                it = starts_.find(uint32_t(t));
            }
            if (it->second.wanted) return;
            it->second.wanted = true;
            it->second.guess = !sure;
            wanted.push_back(uint32_t(t));
        };
        std::vector<uint32_t> named;
        for (const auto& [offset, s] : starts_) if (s.source != Source::Code && certain(s.source) == sure) named.push_back(offset);
        for (const uint32_t o : named) go(o, true);
        while (!wanted.empty()) {
            const Found* const f = starts_.at(wanted.back()).found.get();
            wanted.pop_back();
            if (!f) continue;
            for (const uint32_t c : f->calls) go(branch_target(c, module_.code.word(c)), true);
            for (const int64_t t : f->leaves) go(t, false);
        }
    }
    const auto lost = [&](int64_t t) { return t >= 0 && rejected_.count(uint32_t(t)) && !starts_.count(uint32_t(t)); };
    for (auto it = starts_.begin(); it != starts_.end();) {
        const Start& s = it->second;
        bool wrong = false;
        if (s.wanted && s.guess && s.found) {
            wrong = !plausible(*s.found, false) || std::any_of(s.found->leaves.begin(), s.found->leaves.end(), lost) ||
                    std::any_of(s.found->calls.begin(), s.found->calls.end(), [&](uint32_t c) { return lost(branch_target(c, module_.code.word(c))); });
            if (wrong) rejected_.insert(it->first);
        }
        if (s.wanted && !wrong) { ++it; continue; }
        it = starts_.erase(it);
        changed = true;
    }
    return changed;
}

void Finder::settle() {
    for (;; ++rounds_) {
        if (rounds_ > 100000) { unit_.problem("the analysis goes round in circles: please report the module"); return; }
        const std::vector<uint32_t> work = plan();
        if (work.empty()) {
            if (hardened_ || behave() || sweep()) continue;
            return;
        }
        std::vector<Task> tasks;
        tasks.reserve(work.size());
        for (const uint32_t o : work) tasks.push_back(task(o, starts_.at(o)));
        std::vector<Found> found(work.size());
        parallel(work.size(), [&](size_t k, unsigned worker) { found[k] = examine(module_, tasks[k], pools_[worker]); });
        for (size_t k = 0; k < work.size(); ++k) if (starts_.count(work[k])) take(work[k], std::move(found[k]));
    }
}

Analysis Finder::run() {
    gather();
    settle();
    while (pointed()) settle();
    for (int round = 0; round < 8 && gaps(); ++round) {
        settle();
        while (pointed()) settle();
    }
    return answer();
}

}  // namespace nue::legacy::arm::tool::a64::find
