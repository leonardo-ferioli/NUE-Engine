// Functions that nothing calls: a pointer in data names them, code makes their address, or they stand between two others. All of these are guesses, and what is not
// plausible is dropped without a problem.
#include "a64/analyse/find.hpp"

namespace nue::legacy::arm::tool::a64::find {

void Finder::cover() {
    for (uint8_t& m : module_.marks) m &= uint8_t(~(Module::Reached | Module::Constant | Module::Target | Module::Owned));
    for (const auto& [offset, s] : starts_) {
        if (s.size) module_.mark(offset, uint64_t(offset) + s.size, Module::Owned);
        if (!s.found) continue;
        for (const auto& [from, to] : s.found->runs) module_.mark(from, to, Module::Reached);
        for (const auto& [at, bytes] : s.found->constants) module_.mark(at, uint64_t(at) + bytes, Module::Constant);
        for (const auto& [br, to] : s.found->tables.targets) for (const uint32_t t : to) module_.mark(t, Module::Target);
        for (const uint32_t t : s.found->own) module_.mark(t, Module::Target);
    }
}

const Finder::Start* Finder::owner(uint32_t offset) const {
    auto it = starts_.upper_bound(offset);
    if (it == starts_.begin()) return nullptr;
    --it;
    if (it->second.part) it = starts_.find(it->second.outer);
    if (it == starts_.end()) return nullptr;
    const uint64_t end = it->second.size ? uint64_t(it->first) + it->second.size : it->second.found ? it->second.found->end : 0;
    return offset < end ? &it->second : nullptr;
}

// Relocations are addresses for certain, and what stands there may still be data: a table, the end of a section, the module's own beginning (target 0).
bool Finder::pointed() {
    cover();
    bool news = false;
    const auto consider = [&](int64_t t, Source source) {
        if (t <= 0 || !module_.code.runs(t) || !module_.code.word(t) || module_.marked(t, Module::Constant | Module::Target)) return;
        const uint32_t o = uint32_t(t);
        if (starts_.count(o) || rejected_.count(o)) return;
        // It may be in the middle of a function: `goto *labels[n]`, when nothing says what labels are. The part from there on is a function too, and the jump gets there like to any other.
        news = add(o, 0, false, true, source) || news;
    };
    for (const auto& [at, target] : module_.memory.pointers()) if (target <= 0xFFFFFFFF) consider(int64_t(target), Source::Pointer);
    std::vector<uint32_t> made;
    for (const auto& [offset, s] : starts_) if (s.found) made.insert(made.end(), s.found->addresses.begin(), s.found->addresses.end());
    std::sort(made.begin(), made.end());
    made.erase(std::unique(made.begin(), made.end()), made.end());
    for (const uint32_t t : made) consider(int64_t(t), Source::Address);
    return news;
}

bool Finder::gaps() {
    cover();
    struct Hole { uint32_t from, to; std::vector<uint32_t> functions, unread; };
    std::vector<Hole> holes;
    for (const Code::Region& r : module_.code.regions()) {
        const uint8_t* const marks = module_.marks.data() + r.first;
        for (size_t k = 0; k < r.words.size();) {
            const auto taken = [&](size_t j) { return (marks[j] & (Module::Reached | Module::Constant | Module::Owned)) || r.flows[j] == Flow::Data; };
            if (taken(k) || padding(r.words[k])) { ++k; continue; }
            const size_t from = k;
            size_t last = k;
            for (; k < r.words.size() && !taken(k); ++k) if (!padding(r.words[k])) last = k;
            holes.push_back({r.begin + uint32_t(from * 4), r.begin + uint32_t((last + 1) * 4), {}, {}});
        }
    }
    parallel(holes.size(), [&](size_t n, unsigned worker) {
        Hole& hole = holes[n];
        const Start* const f = owner(hole.from);
        if (f && f->found && !f->found->tables.unresolved.empty()) return;                                        // most likely what a jump of that function goes to
        std::vector<std::pair<uint32_t, uint32_t>> runs;                                                          // of the functions that were found in it, and of their tables
        for (uint32_t at = hole.from; at < hole.to;) {
            const auto in = std::find_if(runs.begin(), runs.end(), [&](const auto& r) { return at >= r.first && at < r.second; });
            if (in != runs.end()) { at = in->second; continue; }
            if (padding(module_.code.word(at))) { at += 4; continue; }
            if (module_.code.runs(at)) {
                Task t;
                t.start = at;
                t.limit = hole.to;
                const Found found = examine(module_, t, pools_[worker]);
                if (plausible(found, true)) {
                    hole.functions.push_back(at);
                    runs.insert(runs.end(), found.runs.begin(), found.runs.end());
                    for (const auto& [from, bytes] : found.constants) runs.emplace_back(from & ~3u, (from + bytes + 3) & ~3u);
                    continue;
                }
            }
            hole.unread.push_back(at);                                                                             // the next chance is behind something that ends a way, or that is no code
            for (bool ended = false; at < hole.to && !ended; at += 4) {
                const Flow flow = module_.code.flow(at);
                ended = flow == Flow::Branch || flow == Flow::Return || flow == Flow::Jump || flow == Flow::Stop || flow == Flow::Bad;
            }
        }
    });
    bool news = false;
    unread_.clear();
    for (const Hole& hole : holes) {
        for (const uint32_t o : hole.functions) news = add(o, 0, false, true, Source::Gap) || news;
        unread_.insert(unread_.end(), hole.unread.begin(), hole.unread.end());
    }
    return news;
}

}  // namespace nue::legacy::arm::tool::a64::find
