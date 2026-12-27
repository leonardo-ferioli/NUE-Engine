// Functions that no call names: callbacks, handlers, virtual methods. A relocation says which word is an address, and leaves open what is there; any other word only looks
// like one. Such a function counts when all of it decodes, when it runs into nothing that is data, and when something about its place speaks for it.
//
// The rules about the place are those of ndskit's recomp/discover.py, number 7 there (MIT, Copyright (c) 2026 Samuele Voltan, commit 3d7135b; licenses/ndskit-MIT.txt of
// src/legacy/arm), translated; its author held them against the functions that Ghidra finds in several cartridges. Added: Thumb code behind ARM code and the other way
// round, filler between functions, relocations, what the loader says, text, and code in which nearly everything has a condition.
#include "a32/analyse/find.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
bool calls(const Instr& i) { return i.op == Op::Bl || i.op == Op::Blx || i.op == Op::BlSecond || i.op == Op::BlxSecond; }
bool goes_away(const Instr& i) { return i.op != Op::Undefined && i.writes_pc() && i.cond == kAlways; }
bool returns(const Instr& i) { return i.cond == kAlways && ((i.op == Op::Bx && i.rm == 14) || (i.op == Op::Ldm && i.rn == 13 && i.list >> 15)); }
bool filler(const Instr& i) { return i.thumb && (i.raw == 0 || i.raw == 0x46C0); }
bool small(uint32_t v) { return v < 0x1000 || v > 0xFFFFF000; }
}  // namespace

bool Finder::is_code(uint32_t address) const {
    if (cover_.any(address & ~3u) || cover_.any(address | 1)) return true;
    const uint32_t before = ((address & ~1u) - 2) | 1;
    return cover_.any(before) && image_.instruction(before).size == 4;
}
bool Finder::prologue(uint32_t key) const {
    const Instr i = image_.instruction(key);
    if (i.op != Op::Stm || i.rn != 13 || !i.writeback || i.add || !i.pre || i.cond != kAlways) return false;
    if (i.list >> 14 & 1) return true;
    return !(i.list & ~15u) && prologue(i.end() | (key & 1));           // push {r0-r3} first: a function with a variable number of arguments
}
bool Finder::behind_a_pool(uint32_t address) const {                    // up to four literals that the code before them loads, behind a way out
    for (uint32_t n = 1; n <= 4; ++n) {
        const uint32_t pool = address - 4 * n;
        if (is_code(pool - 4) || !goes_away(image_.instruction(pool - 4))) continue;
        uint32_t loaded = 0;
        for (uint32_t pc = pool - 64; pc < pool - 4; pc += 4) {
            const Instr i = image_.instruction(pc);
            if (i.op == Op::Ldr && i.target != kUnknown && i.target >= pool && i.target < address) loaded |= 1u << ((i.target - pool) / 4);
        }
        if (loaded == (1u << n) - 1) return true;
    }
    return false;
}
bool Finder::ends_there(uint32_t key) const {
    const uint32_t address = key & ~1u;
    if (read_as_data(address - 2)) return true;
    // the last instruction before it, in either state, that is known to be code
    for (const uint32_t before : {address - 4, (address - 2) | 1, (address - 4) | 1}) {
        if ((!(before & 1) && (before & 3)) || !cover_.any(before)) continue;
        const Instr i = image_.instruction(before);
        if (i.end() != address) continue;
        if (goes_away(i)) return true;
        for (const uint32_t f : cover_.of(before)) if (functions_.at(f).ends.count(i.pc)) return true;                  // a call that does not come back
        return false;
    }
    if (key & 1) {
        Instr i = image_.instruction((address - 2) | 1);
        if (filler(i) && address % 4 == 0) i = image_.instruction((address - 4) | 1);
        return returns(i) || (i.op == Op::Bx && i.rm < 4);              // of a function that nobody has reached; Thumb of the ARMv4T returns through a low register
    }
    return returns(image_.instruction(address - 4)) || behind_a_pool(address);
}
// A few instructions that end in a return, and then known code or a prologue: `mvn r0, #1; bx lr` among the methods of a class.
bool Finder::fills_a_gap(uint32_t key) const {
    uint32_t at = key;
    for (int n = 0; n < 4; ++n) {
        const Instr i = image_.instruction(at);
        if (i.op == Op::Undefined || i.cond != kAlways || is_code(i.pc) || read_as_data(i.pc)) return false;
        const uint32_t next = i.end() | (key & 1);
        if (!i.writes_pc()) { at = next; continue; }
        if (!returns(i)) return false;
        for (const uint32_t behind : {next, next + 4, next + 8}) if (cover_.any(behind) || known_.entries.count(behind) || prologue(behind)) return true;
        return false;
    }
    return false;
}
bool Finder::like_a_veneer(uint32_t key) const {                        // ldr r12, =f; [one more;] bx r12
    const Instr load = image_.instruction(key);
    if ((key & 1) || load.op != Op::Ldr || load.target == kUnknown || load.cond != kAlways || load.rd > 12) return false;
    for (uint32_t pc = load.end(); pc < load.end() + 8; pc += 4) {
        const Instr i = image_.instruction(pc);
        if (i.op == Op::Bx && i.rm == load.rd && i.cond == kAlways) return true;
        if (i.op == Op::Undefined || i.writes_pc() || calls(i) || i.rd == load.rd) return false;
    }
    return false;
}
// In a table: a word beside it names a function. Pointers to C++ methods come with one or two small numbers, so the neighbour may be 8 or 12 bytes away.
bool Finder::beside_a_function(uint32_t place) const {
    std::vector<uint32_t> beside{place - 4, place + 4};
    const auto word = [&](uint32_t at) { return image_.program().bytes(at, 4).empty() ? std::nullopt : std::optional<uint32_t>(image_.read(at, 4)); };
    const auto small_word = [&](uint32_t at) { const auto v = word(at); return v && small(*v); };
    if (small_word(place + 4)) { beside.push_back(place + 8); if (small_word(place + 8)) beside.push_back(place + 12); }
    if (small_word(place - 4)) { beside.push_back(place - 8); if (small_word(place - 8)) beside.push_back(place - 12); }
    return std::any_of(beside.begin(), beside.end(), [&](uint32_t at) {
        const auto v = word(at);
        if (!v || !image_.code(*v & ~1u) || (!(*v & 1) && (*v & 3))) return false;
        return known_.entries.count(*v) || likely_.count(*v) || prologue(*v) || like_a_veneer(*v);
    });
}

const char* Finder::faults(uint32_t key, const Walked& w) const {
    const std::map<uint32_t, Instr>& code = w.function.code;
    for (const Trouble& t : w.troubles) {
        if (t.kind == Trouble::NoInstruction) return "it comes to a word that is no instruction";
        if (t.kind == Trouble::Outside) return "it leaves the code of the program";
        if (t.evidence()) return "it runs into data";
    }
    if (code.empty()) return "nothing is there";
    size_t conditional = 0;
    bool comes_back = false;
    for (const auto& [pc, i] : code) {
        comes_back |= i.writes_pc() && i.op != Op::B;
        if (odd_code(i)) return "nobody writes such instructions";
        conditional += i.cond != kAlways;
    }
    if (!(key & 1) && code.size() >= 5 && conditional * 5 > code.size() * 4) return "nearly every instruction has a condition";
    // A string: printable, up to its end or for as long as we look. Thumb code can be that as well (`bx lr` is "pG"), but no text says how to return.
    if (comes_back) return nullptr;
    const std::span<const uint8_t> bytes = image_.program().bytes(key & ~1u, 8);
    size_t printable = 0;
    while (printable < bytes.size() && bytes[printable] >= 0x20 && bytes[printable] < 0x7F) ++printable;
    if (printable == 8 || (printable >= 4 && printable < bytes.size() && bytes[printable] == 0)) return "it is text";
    return nullptr;
}
// Two guesses can speak against each other. What is wrong by itself says nothing about others, and between the states the one that opens with a frame wins, or the longer one.
const char* Finder::against(uint32_t key, const Walked& w, bool trial) const {
    if (const char* const why = faults(key, w)) return why;
    const bool frame = prologue(key);
    const auto stronger = [&](uint32_t other) {
        if (trial || proven_.count(other)) return true;
        const Walked& o = functions_.at(other);
        if (faults(other, o)) return false;
        return prologue(other) != frame ? !frame : o.function.code.size() > w.function.code.size();
    };
    const auto reads = [&](uint32_t address) {
        const std::vector<uint32_t> readers = readers_.of(address | 1);
        return std::any_of(readers.begin(), readers.end(), [&](uint32_t f) { return trial || proven_.count(f) || !faults(f, functions_.at(f)); });
    };
    const auto covers = [&](uint32_t other_key) {
        if (!cover_.any(other_key)) return false;
        const std::vector<uint32_t> owners = cover_.of(other_key);
        return std::any_of(owners.begin(), owners.end(), stronger);
    };
    for (const auto& [pc, i] : w.function.code) {
        if ((read_as_data(pc) && reads(pc)) || (read_as_data(i.end() - 2) && reads(i.end() - 2))) return "other code reads it as data";
        if (key & 1 ? covers(pc & ~3u) : covers(pc | 1) || covers((pc + 2) | 1)) return "code of the other state is there";
        if (trial && !frame && cover_.any(pc | (key & 1))) return "it runs into the middle of a function";
    }
    return nullptr;
}
bool Finder::try_out(uint32_t key, size_t least) {
    const auto [it, fresh] = tried_.try_emplace(key, false, size_t(0));
    if (fresh) {
        const Walked w = Walker(unit_.options, machine_, known_, key).run();
        it->second = {against(key, w, true) == nullptr, w.function.code.size()};
    }
    return it->second.first && it->second.second >= least;
}

bool Finder::follow_relocations() {
    tried_.clear();
    bool more = false;
    for (const Pointer& p : unit_.program.pointers) {
        const uint32_t key = uint32_t(p.target), address = key & ~1u;
        if (known_.entries.count(key) || known_.middles.count(key) || refused_.count(key)) continue;
        if (!image_.code(address) || (!(key & 1) && (address & 3)) || read_as_data(address) || known_.is_data(address, 2)) continue;
        if (table_words_.count(uint32_t(p.at))) continue;                               // a case of a switch
        if (cover_.any(key) && !ends_there(key)) {                                      // somebody wants to go into the middle of this function
            enter_middle(key, cover_.of(key).front());
            more = true;
            continue;
        }
        if (!cover_.any(key) && !(can_start(image_.instruction(key)) && try_out(key, 1))) continue;
        roots_.emplace(key, Source::Pointer);
        more |= want(key, false);
    }
    return more;
}

bool Finder::follow_words() {
    const Program& program = unit_.program;
    tried_.clear();
    likely_.clear();
    std::map<uint32_t, std::vector<uint32_t>> named;                    // by key: where it stands
    std::set<uint32_t> told, chosen;                                    // by the loader; by a table that code goes through, without a bound
    const auto candidate = [&](uint32_t key) {
        const uint32_t address = key & ~1u;
        return image_.code(address) && ((key & 1) || !(address & 3)) && !known_.entries.count(key) && !known_.middles.count(key) && !refused_.count(key) && !read_as_data(address) &&
               !known_.is_data(address, 2);
    };
    const auto stored = [&](uint32_t address) {                         // where the program keeps code until it copies it to its place
        return std::any_of(program.segments.begin(), program.segments.end(), [&](const Segment& s) { return s.stored_at != kNowhere && address - s.stored_at < s.bytes.size(); });
    };
    for (const Function& f : program.functions) if (f.guess && candidate(uint32_t(f.address))) { named[uint32_t(f.address)]; told.insert(uint32_t(f.address)); }
    for (const auto& [key, w] : functions_) for (const uint32_t to : w.maybe) if (candidate(to)) { named[to]; chosen.insert(to); }
    if (!program.relocatable) for (const Segment& s : program.segments) {               // there, only relocations are addresses
        for (uint32_t at = uint32_t(s.address + 3) & ~3u; at + 4 <= s.address + s.bytes.size(); at += 4) {
            const uint8_t* const b = s.bytes.data() + (at - uint32_t(s.address));
            const uint32_t v = b[0] | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
            if (candidate(v) && !stored(v & ~1u) && !is_code(at) && !is_code(at + 2) && !table_words_.count(at)) named[v].push_back(at);
        }
    }
    bool more = false;
    const auto accept = [&](uint32_t key) {
        roots_.emplace(key, told.count(key) ? Source::Loader : Source::Word);
        likely_.insert(key);
        more |= want(key, false);
    };
    std::vector<Candidate> pending;
    for (auto& [key, places] : named) {
        if (cover_.any(key)) {                                          // a function that others end in: an entry when it begins behind an end
            const bool table = std::any_of(places.begin(), places.end(), [&](uint32_t at) { return beside_a_function(at); });
            if ((table || literals_.count(key) || told.count(key) || chosen.count(key)) && ends_there(key)) accept(key);
            continue;
        }
        if (is_code(key & ~1u) || !can_start(image_.instruction(key))) continue;
        if (ends_there(key) && try_out(key, 1)) likely_.insert(key);    // counts as a neighbour, so that a table of tiny methods stands by itself
        pending.push_back({key, std::move(places)});
    }
    count_.words = std::max(count_.words, uint32_t(named.size()));
    for (bool added = true; added;) {                                   // what is accepted speaks for its neighbours
        added = false;
        std::erase_if(pending, [&](const Candidate& c) {
            const bool table = std::any_of(c.places.begin(), c.places.end(), [&](uint32_t at) { return beside_a_function(at); });
            const bool begins = ends_there(c.key);
            const int marks = int(table) + int(begins) + int(literals_.count(c.key) != 0) + int(begins && fills_a_gap(c.key)) + 2 * int(told.count(c.key) != 0) + int(chosen.count(c.key) != 0);
            const bool good = prologue(c.key) || marks >= 2 ? try_out(c.key, 1) : marks == 1 && (try_out(c.key, 4) || (table && like_a_veneer(c.key) && try_out(c.key, 2)));
            if (good) { accept(c.key); added = true; }
            return good;
        });
    }
    for (const Candidate& c : pending) if (told.count(c.key) && refused_.insert(c.key).second) {
        ++count_.dropped;
        unit_.note("{:08X}: the loader took this for a function, and it holds none", c.key);
    }
    return more;
}

bool Finder::refuse() {
    std::set<uint32_t> bad;
    for (const auto& [key, w] : functions_) if (!proven_.count(key) && against(key, w, false)) bad.insert(key);
    if (bad.empty()) return false;
    std::vector<uint32_t> out;
    for (const auto& [key, source] : roots_) {
        const auto f = functions_.find(key);
        if (source < Source::Loader || proven_.count(key) || f == functions_.end()) continue;
        const char* why = bad.count(key) ? against(key, f->second, false) : nullptr;
        if (!why) for (const uint32_t to : f->second.calls) if (bad.count(to) && functions_.at(to).function.code.size() <= 4) why = "what it calls is no code";      // garbage from the start
        if (!why) continue;
        unit_.note("{:08X}: a word names it as a function, but {}", key, why);
        out.push_back(key);
    }
    std::set<uint32_t> callers;
    for (const uint32_t key : out) {
        roots_.erase(key);
        refused_.insert(key);
        ++count_.dropped;
        callers.merge(users(key));
    }
    if (out.empty()) return false;
    sweep();
    again_all(callers);
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
