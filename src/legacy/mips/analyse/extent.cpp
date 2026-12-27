#include "analyse/extent.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>

namespace nue::legacy::mips::recomp::analyser {

namespace {
constexpr uint32_t kExceptionReturn = 0x42000018;                          // eret: no delay slot
constexpr size_t kLookAhead = 2000;                                        // instructions that are read to find out whether a jump stays in the function

std::string hex(uint32_t v) { char text[16]; std::snprintf(text, sizeof text, "%08X", unsigned(v)); return text; }
// How far the stack pointer is from where it was when the function was entered, as far as that is known.
int32_t sp_moved(const State& s) { return s.r[29].kind == Value::unknown && s.r[29].root == 29 ? int32_t(s.r[29].add) : 0; }
bool stops_the_program(const Instruction& i) { return i.op() == 0 && (i.function() == 0x0C || i.function() == 0x0D); }       // syscall, break

class Walker {
public:
    Walker(const Image& image, const Code& code, const Extent& extent, const Starts& starts, const TableStarts& tables, const std::set<uint32_t>& no_way_back)
        : image_(image), code_(code), extent_(extent), starts_(starts), tables_(tables), no_way_back_(no_way_back), limit_(extent.limit), tracker_(image) {}

    Walk run();

private:
    struct Path { uint32_t address; State state; };
    struct Distant { uint32_t target, from; bool relative; State state; };
    struct Ended { uint32_t site, next; State state; };

    bool mine(uint32_t address) const { return address >= extent_.begin && address < limit_ && code_.has(address); }
    void set(uint32_t address, uint8_t mark);
    void problem(uint32_t address, std::string text) { w_.problems.push_back({address, std::move(text)}); }
    void leave(uint32_t from, uint32_t target, int section = -1) { w_.leaves.push_back({from, target, section, false}); w_.goes_away = true; }
    void join(uint32_t from, uint32_t target, State state);
    void perform(State& s, const Instruction& i);
    void follow(uint32_t pc, State s);
    bool transfer(uint32_t* pc, State* s, const Instruction& i);
    void through_register(uint32_t pc, const Value& to, const State& s);
    void home(const State& s);
    void take(uint32_t pc, uint32_t table, const std::vector<uint32_t>& entries, const State& s);
    bool goes_on(uint32_t after, const std::vector<uint32_t>& entries) const;
    bool table_at(uint32_t address) const;
    bool comes_back(uint32_t site, State& s);
    bool decide();
    bool belongs(const Distant& d) const;
    bool rejoins(uint32_t target) const;

    const Image& image_;
    const Code& code_;
    const Extent extent_;
    const Starts& starts_;
    const TableStarts& tables_;
    const std::set<uint32_t>& no_way_back_;
    const uint32_t limit_;
    Tracker tracker_;
    Walk w_;
    std::vector<Path> paths_;
    std::vector<Distant> distant_, away_;                                  // jumps ahead of everything that was reached when they were met: not looked at yet, and found to leave the function
    std::vector<uint32_t> sites_;                                          // where calls come back to
    std::vector<Ended> ended_;                                             // calls that seem to be the end of the function, because `next` looks like another one
};

void Walker::set(uint32_t address, uint8_t mark) {
    const size_t n = (address - extent_.begin) >> 2;
    if (n >= w_.marks.size()) w_.marks.resize(n + 1);
    w_.marks[n] |= mark;
    if (mark & (kReached | kSlot)) w_.end = std::max(w_.end, address + 4);
}

Walk Walker::run() {
    w_.begin = w_.end = extent_.begin;
    for (uint32_t address : extent_.landings) if (mine(address)) join(address, address, tracker_.nothing());
    paths_.push_back({extent_.begin, tracker_.entry()});
    do {
        while (!paths_.empty()) {
            Path p = std::move(paths_.back());
            paths_.pop_back();
            follow(p.address, std::move(p.state));
        }
    } while (decide());
    for (const Distant& d : away_) { leave(d.from, d.target); if (sp_moved(d.state)) w_.unbalanced = true; }
    w_.labels.insert(sites_.begin(), sites_.end());
    std::erase_if(w_.labels, [&](uint32_t address) { return !(w_.mark(address) & kReached); });       // a call at the very end, a branch to a word that is no instruction
    return std::move(w_);
}

// Control goes from a jump or a branch at `from` to `target`, which is in this function.
void Walker::join(uint32_t from, uint32_t target, State state) {
    if (target != extent_.begin && image_.imported(target)) { leave(from, target); return; }
    w_.labels.insert(target);
    set(target, kJoined);
    if (!(w_.mark(target) & kReached)) paths_.push_back({target, std::move(state)});
}

void Walker::perform(State& s, const Instruction& i) {
    const Tracker::Seen seen = tracker_.step(s, i);
    if (seen.formed) w_.formed.insert(seen.address);
    if (seen.touched) w_.touched.insert(seen.address);
    w_.odd_reads += seen.odd;
}

void Walker::follow(uint32_t pc, State s) {
    for (;;) {
        if (pc < code_.end && image_.excluded(pc)) { problem(pc, "control goes on into a range that the configuration calls data"); return; }
        if (pc >= limit_) {
            if (limit_ >= code_.end) { problem(pc - 4, "the function that begins at " + hex(extent_.begin) + " runs off the end of its section"); return; }
            w_.falls = true;
            w_.leaves.push_back({pc - 4, limit_, int(code_.section), false});
            return;
        }
        if (w_.mark(pc) & kReached) return;
        if (pc != extent_.begin && image_.imported(pc)) { leave(pc - 4, pc); return; }
        const Instruction& i = code_.at(pc);
        if (!i.valid) { problem(pc, hex(i.word) + " is not an instruction of the " + profile_name(i.profile) + ", and the function that begins at " + hex(extent_.begin) + " comes to it"); return; }
        set(pc, kReached);
        if (i.transfers()) {
            if (!transfer(&pc, &s, i)) return;
            continue;
        }
        perform(s, i);
        pc += 4;
        if (i.word == kExceptionReturn) { w_.comes_home = true; return; }
        if (stops_the_program(i)) {
            tracker_.called(s);
            if (!comes_back(pc, s)) return;
        }
    }
}

// A branch or jump and its delay slot. True when control goes on at *pc, which is then after both.
bool Walker::transfer(uint32_t* at, State* state, const Instruction& i) {
    const uint32_t pc = *at, slot = pc + 4, back = pc + 8;
    State& s = *state;
    if (slot >= limit_) { problem(pc, slot >= code_.end ? "a branch is the last word of its section: it has no delay slot" : "the delay slot of this branch is the beginning of another function"); return false; }
    const Instruction& d = code_.at(slot);
    if (image_.excluded(slot) || !d.valid) { problem(slot, "the delay slot of the branch before it is not an instruction (" + hex(d.word) + ")"); return false; }
    set(slot, kSlot);

    // what the branch looks at is read before the slot runs, and the link is written before it
    w_.odd_reads += Tracker::odd(s, i);
    const Value to = s.r[i.rs()];
    const Tracker::Test test = Tracker::test(s, i);
    if (i.links()) tracker_.link(s, i.jump_register() ? i.rd() : 31, back);
    std::optional<State> annulled;                                         // a likely branch that is not taken: its slot does not run
    if (i.likely()) annulled = s;
    if (d.transfers()) problem(slot, "a branch in the delay slot of the branch at " + hex(pc));
    else perform(s, d);
    if (stops_the_program(d)) sites_.push_back(back);

    if (i.jump_register()) {
        if (!i.links() || i.rd() == 0) {                                   // jalr $0 keeps no way back: a jr
            if (i.rs() == 31) { home(s); return false; }
            if (Tracker::return_address(to)) { home(s); w_.returns.insert(pc); return false; }
            through_register(pc, to, s);
            return false;
        }
        if (to.kind == Value::constant && !to.memory) w_.calls.push_back({pc, to.add, -1, s.kept_ra});
        tracker_.called(s);
        *at = back;
        return comes_back(back, s);
    }

    uint32_t target = i.target();
    int section = -1;
    if (i.jump()) if (const ProgramRelocation* r = image_.relocation(code_.section, pc); r && r->type == RelocationType::jump26) section = int(r->target_section);
    if (i.links()) {
        *at = back;
        const bool never = i.branch() && i.rs() == 0 && !(i.rt() & 1);     // bltzal zero: writes ra and does nothing else
        if (target == back || never) {                                     // where am I: ra holds the address of what comes next
            sites_.push_back(back);
            return true;
        }
        w_.calls.push_back({pc, target, section, s.kept_ra});
        tracker_.called(s);
        if (i.jump() || i.rs() == 0) return comes_back(back, s);
        sites_.push_back(back);                                            // bltzal, bgezal: it goes on there also without calling
        return true;
    }

    const bool always = i.always();
    if (test.known && test.when_taken) s.know(test.bound);
    if (!mine(target) || (section >= 0 && uint32_t(section) != code_.section)) {
        if (i.branch() && image_.holders(target).empty() && !image_.imported(target)) problem(pc, "a branch to " + hex(target) + ", which is not in the program");
        else leave(pc, target, section);
        if (always) return false;
    } else if (!always || extent_.sized || target <= pc || target < w_.end || (w_.mark(target) & kReached)) {
        join(pc, target, s);
        if (always && target <= pc) w_.stops = true;
        if (always) return false;
    } else {
        distant_.push_back({target, pc, i.branch(), std::move(s)});
        return false;
    }
    if (annulled) s = std::move(*annulled);
    else if (test.known && test.when_taken) s.bounds.pop_back();
    if (test.known && !test.when_taken) s.know(test.bound);
    *at = back;
    return true;
}

void Walker::home(const State& s) {
    w_.comes_home = true;
    if (sp_moved(s)) w_.unbalanced = true;
    if (sp_moved(s) < 0 && s.site && !extent_.sized) w_.no_way_back.insert(s.site);
}

// jr, and not a return: a jump table, or a pointer.
void Walker::through_register(uint32_t pc, const Value& to, const State& s) {
    const auto inside = [&](uint32_t address) { return mine(address); };
    const auto configured = image_.config.jump_tables.find(pc);
    if (configured != image_.config.jump_tables.end() && !configured->second.empty()) {
        if (std::all_of(configured->second.begin(), configured->second.end(), inside)) { take(pc, 0, configured->second, s); return; }
        // in overlays another one has its jump at this address
        if (image_.holders(pc).size() < 2) problem(pc, "the jump table of the configuration has a target outside the function that begins at " + hex(extent_.begin));
    }
    Table t;
    if (find_table(image_, code_, s, to, extent_.begin, limit_, tables_, &t)) {
        // An array of functions is read by the same instructions as the table of a switch. Functions begin with a frame, and they are not here.
        const size_t frames = size_t(std::count_if(t.entries.begin(), t.entries.end(), [&](uint32_t e) { return makes_frame(code_.word(e)); }));
        const bool ours = std::all_of(t.entries.begin(), t.entries.end(), inside) && frames * 2 < t.entries.size();
        if (ours && (t.bounded || goes_on(pc + 8, t.entries))) {
            take(pc, t.address, t.entries, s);
            w_.read.push_back(std::move(t));
            return;
        }
        if (t.bounded) for (uint32_t entry : t.entries) leave(pc, entry, int(code_.section));
    }
    w_.pointer_jumps.insert(pc);
    w_.goes_away = true;
    if (to.kind == Value::constant && !to.memory) leave(pc, to.add);
}

void Walker::take(uint32_t pc, uint32_t table, const std::vector<uint32_t>& entries, const State& s) {
    JumpTable t;
    t.jump = pc;
    t.table = table;
    for (uint32_t entry : entries) {
        if (std::find(t.targets.begin(), t.targets.end(), entry) != t.targets.end()) continue;
        t.targets.push_back(entry);
        join(pc, entry, s);
    }
    w_.tables.push_back(std::move(t));
}

// Nothing comes to the instruction after a `jr` by itself, so when the jump is a switch something else does: one of its own cases, or a branch.
bool Walker::goes_on(uint32_t after, const std::vector<uint32_t>& entries) const {
    uint32_t at = after;
    while (at < limit_ && code_.word(at) == 0) at += 4;
    if (at >= limit_) return true;
    for (uint32_t place : {after, at}) if ((w_.mark(place) & (kReached | kJoined)) || std::find(entries.begin(), entries.end(), place) != entries.end()) return true;
    return false;
}

// Two addresses of code in a row: a jump table, which decodes to instructions well enough. One alone can be an instruction (0x00108080 is sll s0, s0, 2 and an address of the PlayStation 2).
bool Walker::table_at(uint32_t address) const {
    for (uint32_t at : {address, address + 4}) if (at >= limit_ || image_.holders(code_.word(at)).empty()) return false;
    return true;
}

// Whether the instructions at `site`, after a call, a syscall or a break, are what runs when it comes back. A compiler writes nothing there when it knows that it does not: another function follows, or
// data, and it must not become part of this one.
bool Walker::comes_back(uint32_t site, State& s) {
    s.site = site;
    uint32_t at = site;
    while (at < limit_ && code_.word(at) == 0 && !image_.excluded(at)) at += 4;
    if (at >= limit_) {
        // Nothing but nops up to the next function. More than its alignment asks for were written on purpose, and are taken along: when the call comes back, control reaches that function through them.
        const bool padding = (limit_ % 16 == 0 && limit_ - site < 16) || (limit_ % 8 == 0 && limit_ - site < 8);
        if (limit_ < code_.end && !padding) for (uint32_t pad = site; pad < limit_; pad += 4) set(pad, kReached);
        sites_.push_back(site);
        w_.stops = true;
        return false;
    }
    if (image_.excluded(at) || !code_.at(at).valid || table_at(at)) { w_.stops = true; return false; }
    if (!extent_.sized && !(w_.mark(at) & kJoined) && (no_way_back_.count(site) || prologue(code_, at))) {
        w_.stops = true;
        ended_.push_back({site, at, s});
        return false;
    }
    sites_.push_back(site);
    set(site, kAfterCall);
    set(at, kAfterCall);
    return true;
}

// ---- jumps ahead. `j` and `b` that go beyond everything known of the function so far are either its own (the condition of a loop, the end of a switch) or go to another function that ends this one's work.
// When every other path has been followed there is enough to tell.
bool Walker::decide() {
    for (size_t n = 0; n < away_.size(); ++n) if (away_[n].target < w_.end) {                     // the function goes on behind it after all
        Distant d = std::move(away_[n]);
        away_.erase(away_.begin() + ptrdiff_t(n));
        join(d.from, d.target, std::move(d.state));
        return true;
    }
    for (size_t n = 0; n < ended_.size(); ++n) if (w_.mark(ended_[n].next) & kJoined) {           // something in this function jumps there: no other function begins there
        Ended e = std::move(ended_[n]);
        ended_.erase(ended_.begin() + ptrdiff_t(n));
        sites_.push_back(e.site);
        set(e.site, kAfterCall);
        paths_.push_back({e.site, std::move(e.state)});
        return true;
    }
    if (distant_.empty()) return false;
    const auto next = std::min_element(distant_.begin(), distant_.end(), [](const Distant& a, const Distant& b) { return a.target < b.target; });
    Distant d = std::move(*next);
    distant_.erase(next);
    if (belongs(d)) join(d.from, d.target, std::move(d.state));
    else away_.push_back(std::move(d));
    return true;
}

bool Walker::belongs(const Distant& d) const {
    if (d.target < w_.end) return true;
    if (starts_(d.target) || prologue(code_, d.target)) return false;
    const int32_t moved = sp_moved(d.state);
    if (moved < 0) return true;                                            // its frame is still there
    if (moved > 0 || d.state.framed) return false;                         // it was given back: the work here is done
    bool gap = false;
    for (uint32_t at = w_.end; at < d.target && !gap; at += 4) gap = code_.word(at) != 0;
    if (!gap) return true;                                                 // what comes next, after padding
    return rejoins(d.target) || d.relative;
}

// Whether the code at `target` comes back into what lies between this function's beginning and `target`: the body of a loop whose condition is at its end.
bool Walker::rejoins(uint32_t target) const {
    std::vector<uint32_t> open{target};
    std::set<uint32_t> seen;
    while (!open.empty() && seen.size() < kLookAhead) {
        uint32_t pc = open.back();
        open.pop_back();
        for (; pc < limit_ && seen.size() < kLookAhead && seen.insert(pc).second; pc += 4) {
            const Instruction& i = code_.at(pc);
            if (!i.valid) break;
            if (!i.transfers() || i.links()) continue;
            if (i.jump_register()) break;
            const uint32_t to = i.target();
            if (to > extent_.begin && to < target) return true;
            if (to >= target && to < limit_) open.push_back(to);
            if (i.always()) break;
        }
    }
    return false;
}
}  // namespace

Walk walk(const Image& image, const Code& code, const Extent& extent, const Starts& starts) {
    // What a walk learns at its end can change its beginning. Two tables of one function often lie one after the other: the first, when nothing says how long it is, runs into the second, until the second is
    // known. And a function that would return without giving its frame back did not get there: its last call never comes back, and what follows it, without a frame of its own, is another function.
    TableStarts tables;
    std::set<uint32_t> no_way_back;
    for (;;) {
        Walk w = Walker(image, code, extent, starts, tables, no_way_back).run();
        bool again = false;
        for (uint32_t site : w.no_way_back) again = no_way_back.insert(site).second || again;
        for (const Table& t : w.read) if (tables.insert({t.section, t.address}).second)
            for (const Table& other : w.read) again = again || (!other.bounded && other.section == t.section && t.address > other.address && t.address < other.end());
        if (!again) return w;
    }
}

}  // namespace nue::legacy::mips::recomp::analyser
