#include "a32/analyse/find.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
constexpr uint32_t kWalks = 200;                // of one function, before it stays as it is
}  // namespace

// ---- Cover
uint32_t Cover::first(uint32_t key) const {
    const auto page = pages_.find(key >> 12);
    return page == pages_.end() ? kNobody : (*page->second)[slot(key)];
}
void Cover::add(uint32_t key, uint32_t function) {
    std::unique_ptr<Page>& page = pages_[key >> 12];
    if (!page) { page = std::make_unique<Page>(); page->fill(kNobody); }
    uint32_t& owner = (*page)[slot(key)];
    if (owner == kNobody) owner = function;
    else if (owner != function) more_[key].insert(function);
}
void Cover::remove(uint32_t key, uint32_t function) {
    const auto page = pages_.find(key >> 12);
    if (page == pages_.end()) return;
    uint32_t& owner = (*page->second)[slot(key)];
    const auto more = more_.find(key);
    if (owner == function) {
        owner = kNobody;
        if (more == more_.end()) return;
        owner = *more->second.begin();
        more->second.erase(more->second.begin());
    } else if (more != more_.end()) more->second.erase(function);
    if (more != more_.end() && more->second.empty()) more_.erase(more);
}
std::vector<uint32_t> Cover::of(uint32_t key) const {
    std::vector<uint32_t> all;
    if (const uint32_t owner = first(key); owner != kNobody) all.push_back(owner);
    if (const auto more = more_.find(key); more != more_.end()) all.insert(all.end(), more->second.begin(), more->second.end());
    std::sort(all.begin(), all.end());
    return all;
}

// ---- Finder
void Finder::enter_middle(uint32_t key, uint32_t owner) {
    known_.middles[key] = owner;
    known_.ways_in[owner].insert(key);
    again(owner);
    again_all(users(key));
    for (const uint32_t f : cover_.of(key)) again(f);
}
bool Finder::want(uint32_t key, bool sure) {
    if (known_.entries.count(key) || known_.middles.count(key)) return true;
    const uint32_t address = key & ~1u;
    if (!image_.code(address) || (!(key & 1) && (address & 3)) || known_.is_data(address, key & 1 ? 2 : 4) || (!sure && refused_.count(key))) return false;
    if (const uint32_t owner = known_.sized_owner(key); owner != kUnknown) {   // the program says that this is one function
        known_.entries.insert(owner);
        dirty_.insert(owner);
        enter_middle(key, owner);
        return true;
    }
    known_.entries.insert(key);
    dirty_.insert(key);
    for (const uint32_t f : cover_.of(key)) again(f);                   // their code ends where this one begins
    return true;
}
void Finder::forget(uint32_t key) {
    const auto it = functions_.find(key);
    if (it == functions_.end()) return;
    const Walked& w = it->second;
    const auto less = [](std::unordered_map<uint32_t, uint32_t>& of, uint32_t what) { if (const auto n = of.find(what); n != of.end() && --n->second == 0) of.erase(n); };
    for (const auto& [pc, i] : w.function.code) cover_.remove(pc | (key & 1), key);
    for (const auto& [at, bytes] : w.function.data) for (uint32_t a = at & ~1u; a < at + bytes; a += 2) readers_.remove(a | 1, key);
    for (const uint32_t v : w.literals) less(literals_, v);
    for (const uint32_t at : w.tables) less(table_words_, at);
    for (const std::set<uint32_t>* const to : {&w.calls, &w.tails}) for (const uint32_t k : *to) if (const auto u = users_.find(k); u != users_.end()) {
        u->second.erase(key);
        if (u->second.empty()) users_.erase(u);
    }
    functions_.erase(it);
}
void Finder::walk(uint32_t key) {
    if (++walks_[key] > kWalks) return;
    Walked fresh = Walker(unit_.options, machine_, known_, key).run();
    forget(key);
    const Walked& w = functions_.emplace(key, std::move(fresh)).first->second;
    const bool sure = proven_.count(key) != 0;
    for (const auto& [pc, i] : w.function.code) cover_.add(pc | (key & 1), key);
    for (const auto& [at, bytes] : w.function.data) for (uint32_t a = at & ~1u; a < at + bytes; a += 2) readers_.add(a | 1, key);
    for (const uint32_t v : w.literals) ++literals_[v];
    for (const uint32_t at : w.tables) ++table_words_[at];
    for (const std::set<uint32_t>* const to : {&w.calls, &w.tails}) for (const uint32_t k : *to) { users_[k].insert(key); want(k, sure); }
}
void Finder::settle() {
    for (int round = 0; round < 64; ++round) {
        while (!dirty_.empty()) {
            const uint32_t key = *dirty_.begin();
            dirty_.erase(dirty_.begin());
            if (known_.entries.count(key)) walk(key);
        }
        const bool returns = learn_returns(), frames = learn_frames();
        if (!returns && !frames) break;
    }
    sweep();
}

// What the entries reach. An address that only discarded code went to is no function.
void Finder::sweep() {
    const auto spread = [&](std::set<uint32_t>& seen, std::vector<uint32_t> ahead) {
        while (!ahead.empty()) {
            uint32_t key = ahead.back();
            ahead.pop_back();
            if (const auto middle = known_.middles.find(key); middle != known_.middles.end()) key = middle->second;
            if (!known_.entries.count(key) || !seen.insert(key).second) continue;
            const auto f = functions_.find(key);
            if (f == functions_.end()) continue;
            ahead.insert(ahead.end(), f->second.calls.begin(), f->second.calls.end());
            ahead.insert(ahead.end(), f->second.tails.begin(), f->second.tails.end());
        }
    };
    std::vector<uint32_t> sure, guessed;
    for (const auto& [key, source] : roots_) (source < Source::Loader ? sure : guessed).push_back(key);
    proven_.clear();
    spread(proven_, sure);
    std::set<uint32_t> all = proven_;
    spread(all, guessed);
    std::vector<uint32_t> gone;
    for (const uint32_t key : known_.entries) if (!all.count(key)) gone.push_back(key);
    for (const uint32_t key : gone) {
        known_.entries.erase(key);
        known_.no_return.erase(key);
        for (auto it = known_.middles.begin(); it != known_.middles.end();) it = it->second == key ? known_.middles.erase(it) : std::next(it);
        known_.ways_in.erase(key);
        forget(key);
    }
}

void Finder::begin() {
    const Program& p = unit_.program;
    const Options& o = unit_.options;
    for (const Range& r : p.data) known_.add_data(uint32_t(r.address), uint32_t(r.size));
    for (const auto& [address, size] : o.data) known_.add_data(uint32_t(address), uint32_t(size));
    for (const Function& f : p.functions) if (f.size && !f.guess) known_.sizes[uint32_t(f.address)] = uint32_t(f.size);
    for (const auto& [address, size] : o.functions) {
        const uint32_t key = uint32_t(address);
        if (const auto it = known_.sizes.find(key); it != known_.sizes.end() && it->second != size) unit_.note("{:08X}: {} bytes, as the options say, and not {} as the program does", key, size, it->second);
        known_.sizes[key] = uint32_t(size);
    }
    for (const uint64_t key : o.no_return) known_.no_return.insert(uint32_t(key));

    const auto root = [&](uint64_t address, Source source, const char* what) {
        const uint32_t key = uint32_t(address);
        const bool code = address <= 0xFFFFFFFF && image_.code(key & ~1u) && ((key & 1) || !(key & 3));
        if (code && known_.sizes.count(key)) known_.entries.insert(key);                // a function with a size of its own, also when it lies inside another
        if (code && want(key)) { roots_.emplace(key, source); again(key); return; }
        // A list of what a run missed may be about several programs that share addresses.
        if (source == Source::Options && !o.entries_file.empty()) unit_.note("entry {:08X}: this program has no code there", address);
        else unit_.problem("{} {:08X}: the program has no code there", what, address);
    };
    if (p.entry != kNowhere) root(p.entry, Source::Program, "the entry of the program");
    for (const Function& f : p.functions) if (!f.guess) root(f.address, Source::Program, "function");
    for (const auto& [address, size] : o.functions) root(address, Source::Options, "[[function]]");
    for (const uint64_t e : o.entries) root(e, Source::Options, "entries:");
}

Analysis Finder::run() {
    begin();
    settle();
    for (int round = 0; round < 32; ++round) {
        bool more = follow_relocations();
        if (more) settle();
        if (follow_words()) { settle(); more = true; }
        if (refuse()) { settle(); more = true; }
        if (share()) { settle(); more = true; }
        if (!more) break;
    }
    land();
    settle();

    Analysis a;
    a.returns_twice = returns_twice();
    report(a);
    return a;
}

}  // namespace nue::legacy::arm::tool::a32
