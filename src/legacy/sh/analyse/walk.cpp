// The walk of a function, without what registers hold. In two respects it is after saturnkit and saturn-recomp (recomp/discover.py: slots that are only slots, code that meets data), and after BlueStingerRecomp
// (translator/analysis/analysis.cpp: finding first, then a body for each function). Notices in ../licenses/, commits in README.md.
#include "analyse/walk.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::sh::recomp::discovery {

void Walker::begin_again() {
    Walk fresh;
    fresh.section = walk_.section;
    fresh.address = walk_.address;
    fresh.size = walk_.size;
    fresh.guess = walk_.guess;
    fresh.kept = walk_.kept;
    fresh.cut = std::move(walk_.cut);
    fresh.both = std::move(walk_.both);
    walk_ = std::move(fresh);
    work_.clear();
    dead_.clear();
    news_ = false;
}

void Walker::reach(uint32_t address, uint8_t how) {
    uint8_t& before = walk_.reached[address];
    if ((before | how) != before) news_ = true;
    before |= how;
    work_.push_back(address);
}

bool Walker::follow() {
    while (!work_.empty()) {
        const uint32_t a = work_.back();
        work_.pop_back();
        line(a);
    }
    return std::exchange(news_, false);
}

bool Walker::own_data(uint32_t a) const {
    const auto at = walk_.literals.find(a);
    if (at != walk_.literals.end()) return true;
    const auto before = walk_.literals.find(a - 2);
    if (before != walk_.literals.end() && before->second.bytes == 4) return true;
    for (const auto* tables : {&walk_.tables, &walk_.handlers})
        for (const auto& [jump, t] : *tables) if (t.covers(a)) return true;
    return false;
}

void Walker::literal(const Instruction& i, uint32_t pc) {
    if (i.op != Op::mov_w_pc && i.op != Op::mov_l_pc) return;    // mova only takes an address: of a table, of data or of code
    const uint32_t address = i.target_from(pc);
    const uint8_t bytes = i.op == Op::mov_l_pc ? 4 : 2;
    if (!map_.holds(address, bytes)) return;
    Literal& l = walk_.literals[address];
    l.bytes = std::max(l.bytes, bytes);
    l.constant = true;
}

void Walker::jump(uint32_t from, uint32_t to) {
    if (map_.inside(to)) return reach(to, kJumped);
    if (map_.program.section_at(to)) walk_.tails.insert(to);     // sections that follow each other
    else dead_.push_back({from, to, "a jump out of its section", false});
}

void Walker::line(uint32_t a) {
    for (;;) {
        if (walk_.starts.count(a)) return;
        if (a != walk_.address && is_function_(a)) { walk_.tails.insert(a); return; }
        if (walk_.cut.count(a)) { walk_.nowhere.insert(a); return; }
        if (!map_.inside(a)) { dead_.push_back({a, a, "the end of its section", false}); return; }
        if (map_.role(a) & kNotCode) { dead_.push_back({a, a, "bytes that the configuration calls no code", false}); return; }
        if (!walk_.both.count(a)) {
            if (map_.is_data(a)) { dead_.push_back({a, a, "data of another function", false}); return; }
            if (own_data(a)) { dead_.push_back({a, a, "its own literals", true}); return; }
        }
        const Instruction& i = map_.at(a);
        if (!i.valid()) { dead_.push_back({a, a, "a word that is no instruction", false}); return; }
        if (i.is(isa::kDelayed)) if (const char* why = refused_in_slot(map_, a + 2)) { dead_.push_back({a, a, why, false}); return; }

        walk_.starts.insert(a);
        news_ = true;
        literal(i, a);
        const uint32_t next = a + length(i);
        if (i.is(isa::kDelayed)) {
            walk_.slots.insert(a + 2);
            const Instruction& slot = map_.at(a + 2);
            // The program counter of a slot is already the destination's. Where it is not known yet, walk_build.cpp comes back to it.
            if (slot.is(isa::kPcRelative) && !i.is(isa::kIndirect) && !i.is(isa::kReturn)) literal(slot, i.target() - 2);
            if (slot.is(isa::kPcRelative) && i.is(isa::kConditional)) literal(slot, a + 2);
        }
        if (i.is(isa::kIndirect)) walk_.indirect.insert(a);
        else if (i.op == Op::bsr) walk_.calls.insert(i.target());
        else if (i.is(isa::kBranch) && !i.is(isa::kReturn)) jump(a, i.target());
        if (always_leaves(i)) return;
        if (i.is(isa::kCall)) walk_.reached[next] |= kReturned;
        a = next;
    }
}

// Data does not decode for longer than this. A longer line is code, and what stops it is a problem.
static constexpr uint32_t kMostBehindCall = 64;                  // bytes

// The address behind a call that `a` can only be reached from: in a straight line, with no jump into it on the way. 0 when there is none.
uint32_t Walker::behind_call(uint32_t a) const {
    for (const uint32_t from = a; from - a <= kMostBehindCall;) {
        const auto how = walk_.reached.find(a);
        const uint8_t bits = how == walk_.reached.end() ? uint8_t(0) : how->second;
        if (bits & (kEntered | kJumped)) return 0;
        if (bits & kReturned) return a;
        if (walk_.starts.count(a - 2) && !map_.at(a - 2).is(isa::kDelayed)) a -= 2;
        else if (walk_.starts.count(a - 4) && map_.at(a - 4).is(isa::kDelayed)) a -= 4;
        else return 0;
    }
    return 0;
}

bool Walker::mend() {
    std::sort(dead_.begin(), dead_.end(), [](const Dead& x, const Dead& y) { return x.at < y.at; });
    walk_.bad.clear();                                           // it is asked again whenever something was followed, and a way that was found since can change the answer
    bool again = false;
    // A call that does not come back (exit, abort, a jump into another program) can have data behind it. They decode for a while, claim literals and jump about; so the lowest one is decided first, and the walk
    // begins again without it.
    for (const Dead& d : dead_) {
        const uint32_t call = behind_call(d.at);
        if (call && !walk_.guess) {
            if (call == d.at && !walk_.starts.count(d.at)) { walk_.nowhere.insert(call); continue; }         // nothing of it was taken for code
            walk_.cut.insert(call);
            return true;
        }
        if (d.own && !walk_.guess) { walk_.both.insert(d.at); again = true; continue; }                      // code that is read as a literal too: a routine that copies itself, a word used twice
        walk_.bad.push_back({d.at, d.why});
        walk_.nowhere.insert(d.to);
    }
    if (again) return true;
    // The same for code that was followed before the literal was found.
    const auto claimed = [&](uint32_t address, uint32_t bytes) {
        for (uint32_t a = address & ~1u; a < address + bytes; a += 2) {
            const bool start = walk_.starts.count(a);
            if ((!start && !walk_.slots.count(a)) || walk_.both.count(a)) continue;
            const uint32_t call = behind_call(start ? a : a - 2);
            if (walk_.guess) walk_.bad.push_back({a, "its own literals"});
            else if (call) { walk_.cut.insert(call); return true; }
            else walk_.both.insert(a);
        }
        return false;
    };
    for (const auto& [address, l] : walk_.literals) if (claimed(address, l.bytes)) return true;
    for (const auto* tables : {&walk_.tables, &walk_.handlers})
        for (const auto& [jump, t] : *tables) for (const ProgramRange& r : t.spans) if (claimed(r.address, r.size)) return true;
    return false;
}

std::vector<Block> blocks_of(const SectionMap& map, const Walk& walk, std::set<uint32_t>* fallen_into) {
    std::vector<Block> blocks;
    std::set<uint32_t> done;
    for (uint32_t first : walk.starts) {
        if (done.count(first)) continue;
        uint32_t a = first;
        for (;;) {
            done.insert(a);
            const Instruction& i = map.at(a);
            a += length(i);
            if (always_leaves(i) || !walk.starts.count(a)) break;
            if (done.count(a)) { if (fallen_into) fallen_into->insert(a); break; }
        }
        blocks.push_back({first, a});
    }
    return blocks;
}

}  // namespace nue::legacy::sh::recomp::discovery
