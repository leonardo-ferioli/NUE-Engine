// All functions of the program, first from the called ones to their callers (what does a call do to FPSCR?), then from the callers to the called ones (in which mode is a function entered?). See modes.md for what this
// takes for granted.
#include "analyse/modes.hpp"

#include "analyse/modes_follow.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp {
namespace modes {
namespace {

class Modes {
public:
    Modes(const Program& program, const Config& config, const Analysis& analysis)
        : whole_(program, config, analysis), count_(uint32_t(analysis.functions.size())), dirty_(count_, 1), asking_(count_), callers_(count_), calls_(count_), uses_(count_), entries_(count_) {}

    void run() {
        look_in_data();
        order();
        settle();
        whole_.late = true;                                      // whoever has not returned by now does not, or not to where it was called from
        std::fill(dirty_.begin(), dirty_.end(), uint8_t(1));
        settle();
        for (uint32_t f = 0; f < count_; ++f) {
            Follower follower(whole_, f);
            follower.run();
            follower.record(&calls_[f], &uses_[f]);
        }
        settle_entries();
    }

    std::map<uint32_t, FpuModes> of(uint32_t f) const {
        std::map<uint32_t, FpuModes> out;
        std::set<uint32_t> seen;
        for (const Use& u : uses_[f]) {
            const FpuModes here = {mode(value(u.pr, entries_[f], kPrBit)), mode(value(u.sz, entries_[f], kSzBit))};
            if (seen.insert(u.address).second) { out[u.address] = here; continue; }
            FpuModes& before = out[u.address];                   // once as a delay slot and once by itself, or on two ways into the same line
            if (before.pr != here.pr) before.pr = Mode::unknown;
            if (before.sz != here.sz) before.sz = Mode::unknown;
        }
        std::erase_if(out, [](const auto& at) { return at.second.pr == Mode::unknown && at.second.sz == Mode::unknown; });
        return out;
    }

private:
    // ---- what a call does
    // Words of the program that are the address of a function, wherever they are; but not the literals of the code, which are followed from where they are loaded to where they go.
    void look_in_data() {
        const Program& p = whole_.program;
        std::vector<std::set<uint32_t>> loaded(p.sections.size());
        for (uint32_t f = 0; f < count_; ++f) {
            const SectionMap& map = *whole_.maps[whole_.analysis.functions[f].section];
            for (uint32_t a : whole_.shapes[f].starts) if (map.at(a).op == Op::mov_l_pc) loaded[map.index].insert(map.at(a).target());
        }
        for (uint32_t s = 0; s < p.sections.size(); ++s) {
            const uint32_t begin = p.sections[s].address, end = begin + uint32_t(p.sections[s].bytes.size());
            uint32_t v = 0;
            for (uint32_t a = (begin + 3) & ~3u; a < end && p.read_word(s, a, &v); a += 4) if (!loaded[s].count(a)) whole_.take(v);
        }
    }

    // Called functions before their callers, as far as there is such an order: most are then followed once.
    void order() {
        std::vector<uint8_t> seen(count_);
        std::vector<std::pair<uint32_t, size_t>> path;           // a function, and how many of the ones it calls have been looked at
        for (uint32_t root = 0; root < count_; ++root) {
            if (seen[root]) continue;
            seen[root] = 1;
            path.emplace_back(root, 0);
            while (!path.empty()) {
                const uint32_t f = path.back().first;
                const std::vector<uint32_t>& callees = whole_.shapes[f].callees;
                if (path.back().second == callees.size()) { order_.push_back(f); path.pop_back(); continue; }
                const uint32_t next = callees[path.back().second++];
                if (!seen[next]) { seen[next] = 1; path.emplace_back(next, 0); }
            }
        }
    }

    void settle() {
        for (bool again = true; again;) {
            again = false;
            for (uint32_t f : order_) {
                if (!dirty_[f]) continue;
                again = true;
                dirty_[f] = 0;
                Follower follower(whole_, f);
                follower.run();
                for (uint32_t callee : follower.called()) callers_[callee].insert(f);
                asking_[f] = follower.asks_anyone();
                const bool changed = meet(&whole_.summaries[f], follower.summary(), nullptr);
                if (changed) for (uint32_t caller : callers_[f]) dirty_[caller] = 1;
                bool other = changed && whole_.taken[f] && joins_anyone(f);
                for (uint32_t g : whole_.newly_taken) other |= joins_anyone(g);
                whole_.newly_taken.clear();
                if (other) for (uint32_t g = 0; g < count_; ++g) if (asking_[g]) dirty_[g] = 1;
            }
        }
    }
    bool joins_anyone(uint32_t f) {
        const Summary& s = whole_.summaries[f];
        return s.returns && meet(&whole_.anyone.out[kFpscr], s.out[kFpscr], nullptr);
    }

    // ---- in which mode a function is entered
    // For each thing it is entered with and each of the two bits: what the callers have there.
    enum Value : uint8_t { nobody = 0, clear = 1, set = 2, either_way = 3 };                                     // together: |
    using Entry = std::array<std::array<uint8_t, 2>, kGiven>;

    static uint8_t value(Bit b, const Entry& e, unsigned which) {
        if (!b.known()) return either_way;
        if (b.of == Bit::kNumber) return b.set ? set : clear;
        const uint8_t v = e[b.of][which];
        return b.set ? uint8_t((v & 1) << 1 | v >> 1) : v;
    }
    static Mode mode(uint8_t v) { return v == clear ? Mode::clear : v == set ? Mode::set : Mode::unknown; }
    static bool come(Entry* into, const Entry& from) {
        bool changed = false;
        for (unsigned k = 0; k < kGiven; ++k) for (unsigned which : {kPrBit, kSzBit}) {
            const uint8_t v = (*into)[k][which] | from[k][which];
            changed |= v != (*into)[k][which];
            (*into)[k][which] = v;
        }
        return changed;
    }
    static Entry anything() { Entry e; for (auto& k : e) k = {either_way, either_way}; return e; }

    // Nobody in the program is seen to call it, and nobody can have its address: it is entered from outside. So are the program itself and what the processor enters by itself, in the middle of anything.
    bool from_outside(uint32_t f) const {
        using Found = GuestFunction::Found;
        const Found found = whole_.analysis.functions[f].found;
        return found == Found::entry || found == Found::vector || (callers_[f].empty() && !whole_.taken[f]);
    }

    void settle_entries() {
        std::vector<uint32_t> waiting;
        std::vector<uint8_t> waits(count_);
        const auto enter = [&](uint32_t f, const Entry& e) { if (come(&entries_[f], e) && !waits[f]) { waits[f] = 1; waiting.push_back(f); } };
        Entry pointer{};                                         // calls that nobody can follow, all together
        const auto drain = [&] {
            while (!waiting.empty()) {
                const uint32_t f = waiting.back();
                waiting.pop_back();
                waits[f] = 0;
                for (const Call& c : calls_[f]) {
                    Entry e = anything();
                    for (unsigned k = 0; k < kGiven; ++k) if (c.callee != kAnyone || k == kFpscr) for (unsigned which : {kPrBit, kSzBit}) e[k][which] = value(c.with[k][which], entries_[f], which);
                    if (c.callee != kAnyone) { enter(c.callee, e); continue; }
                    if (come(&pointer, e)) for (uint32_t g = 0; g < count_; ++g) if (whole_.taken[g]) enter(g, pointer);
                }
            }
        };
        for (uint32_t f = 0; f < count_; ++f) if (from_outside(f)) enter(f, anything());
        drain();
        // Functions that only call each other, or whose address is somewhere and that no call seems to reach.
        for (uint32_t f = 0; f < count_; ++f) if (entries_[f][kFpscr][kPrBit] == nobody || entries_[f][kFpscr][kSzBit] == nobody) { enter(f, anything()); drain(); }
    }

    Whole whole_;
    const uint32_t count_;
    std::vector<uint32_t> order_;
    std::vector<uint8_t> dirty_, asking_;
    std::vector<std::set<uint32_t>> callers_;
    std::vector<std::vector<Call>> calls_;
    std::vector<std::vector<Use>> uses_;
    std::vector<Entry> entries_;
};

}  // namespace
}  // namespace modes

void follow_modes(const Program& program, const Config& config, Analysis& analysis) {
    if (program.profile != Profile::sh4 || analysis.functions.empty()) return;
    std::vector<std::map<uint32_t, FpuModes>> found;
    {
        modes::Modes all(program, config, analysis);
        all.run();
        for (uint32_t f = 0; f < analysis.functions.size(); ++f) found.push_back(all.of(f));
    }
    for (size_t f = 0; f < found.size(); ++f) analysis.functions[f].modes = std::move(found[f]);
}

}  // namespace nue::legacy::sh::recomp
