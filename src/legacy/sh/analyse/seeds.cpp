// What is certain: named functions, and whatever they call or jump to. The two phases, finding everything first and writing bodies when all beginnings are known, are after BlueStingerRecomp
// (translator/analysis/analysis.cpp; notice in ../licenses/): here a function that turns out to run through the beginning of another one is followed again.
#include "analyse/seeds.hpp"
#include "analyse/labels.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::sh::recomp::discovery {

Discovery::Discovery(const Program& p, const Config& c, Problems& problems) : program(p), config(c), sections(p.sections.size()), problems_(problems) {
    for (uint32_t i = 0; i < sections.size(); ++i) {
        sections[i].config = config.section(program.sections[i].name);
        sections[i].map = std::make_unique<SectionMap>(program, i, sections[i].config);
    }
}

bool Discovery::locate(uint32_t from, uint32_t address, uint32_t* section, uint32_t* at) const {
    const auto here = [&](uint32_t i) {
        const SectionMap& map = *sections[i].map;
        const uint32_t a = map.fold(address);
        if (!map.code() || !map.inside(a)) return false;
        *section = i;
        *at = a;
        return true;
    };
    if (here(from)) return true;
    unsigned found = 0;
    for (uint32_t i = 0; i < sections.size() && found < 2; ++i) if (i != from && program.sections[i].resident && here(i)) ++found;
    return found == 1;
}

bool Discovery::add(uint32_t section, uint32_t address, Found found, bool sure, const std::string& name, uint32_t size) {
    const auto [at, fresh] = sections[section].entries.try_emplace(address);
    Entry& e = at->second;
    if (e.name.empty()) e.name = name;
    if (!e.size) e.size = size;
    if (!fresh) {
        if (sure && !e.sure) make_sure(section, address);
        return false;
    }
    e.found = found;
    e.sure = sure;
    sections[section].fresh.insert(address);
    queue_.push_back({section, address});
    return true;
}

// A guess that code which is sure leads to is none. What it leads to is sure as well.
void Discovery::make_sure(uint32_t section, uint32_t address) {
    std::vector<std::pair<uint32_t, uint32_t>> todo = {{section, address}};
    while (!todo.empty()) {
        const auto [where, at] = todo.back();
        todo.pop_back();
        const auto e = sections[where].entries.find(at);
        if (e == sections[where].entries.end() || e->second.sure) continue;
        e->second.sure = true;
        e->second.guess = false;
        const auto w = sections[where].walks.find(at);
        if (w == sections[where].walks.end()) continue;          // it will be followed, and says it then
        uint32_t next = 0, there = 0;
        for (const std::set<uint32_t>* part : {&w->second.calls, &w->second.tails}) for (uint32_t to : *part) if (locate(where, to, &next, &there)) todo.push_back({next, there});
    }
}

bool Discovery::in_sure_code(uint32_t section, uint32_t address) const {
    const Section& s = sections[section];
    for (const auto& [at, w] : s.walks) if (w.starts.count(address) && s.entries.at(at).sure) return true;
    return false;
}

void Discovery::known() {
    if (program.entry) {
        // The one that is there from the start, when several have the address.
        int64_t where = -1;
        for (uint32_t i = 0; i < sections.size(); ++i) {
            const SectionMap& map = *sections[i].map;
            if (map.code() && map.inside(map.fold(program.entry)) && (where < 0 || (program.sections[i].resident && !program.sections[size_t(where)].resident))) where = i;
        }
        if (where < 0) problems_.add(program.entry, "the entry point is in no section that has code");
        else add(uint32_t(where), sections[size_t(where)].map->fold(program.entry), Found::entry, true);
    }
    const auto named = [&](uint32_t section, uint32_t address, const std::string& name, uint32_t size) {
        const SectionMap& map = *sections[section].map;
        const uint32_t at = map.fold(address);
        if (map.code() && map.inside(at)) add(section, at, Found::known, true, name, size);
        else problems_.add(address, "the function " + (name.empty() ? std::string("named here") : name) + " is not in the code of section " + program.sections[section].name);
    };
    for (const ProgramFunction& f : program.functions) named(f.section, f.address, f.name, f.size);
    // read_program has put these in the list. A program that somebody made by hand has not.
    for (uint32_t i = 0; i < sections.size(); ++i) if (sections[i].config) for (const KnownFunction& f : sections[i].config->functions) named(i, f.address, f.name, f.size);
}

Walk Discovery::follow(uint32_t section, uint32_t address, const Kept& kept) {
    Section& s = sections[section];
    const Entry& e = s.entries.at(address);
    Walk w;
    w.section = section;
    w.address = address;
    w.size = e.size;
    w.guess = e.guess;
    w.kept = kept;
    Surroundings around;
    around.is_function = [&s](uint32_t a) { return s.entries.count(a) != 0; };
    around.config = s.config;
    around.tables = &s.tables;
    follow_function(*s.map, around, w);
    return w;
}

void Discovery::goes_to(uint32_t from, uint32_t address, Found found, bool sure) {
    uint32_t section = 0, at = 0;
    if (locate(from, address, &section, &at)) {
        if (!(sections[section].map->role(at) & kNotCode)) add(section, at, found, sure);          // what the configuration calls no code is somebody else's: the call goes through the table when it runs
        return;
    }
    for (uint32_t i = 0; i < sections.size(); ++i) {             // programs that take each other's place: any of them, or none
        const SectionMap& map = *sections[i].map;
        if (map.code() && map.inside(map.fold(address))) maybe_.insert({i, map.fold(address)});
    }
}

void Discovery::commit(Walk w) {
    Section& s = sections[w.section];
    const uint32_t address = w.address;
    const bool sure = s.entries.at(address).sure;
    if (!sure && !w.bad.empty()) {                               // it was good, until something else was found
        s.entries.erase(address);
        s.walks.erase(address);
        s.dropped.insert(address);
        s.gone.insert(address);
        return;
    }
    SectionMap& map = *s.map;
    for (uint32_t a : w.starts) map.mark(a, 2, kStart);
    for (uint32_t a : w.slots) map.mark(a, 2, kSlot);
    for (const auto& [a, l] : w.literals) map.mark(a, l.bytes, kLiteral);
    for (const auto* tables : {&w.tables, &w.handlers}) for (const auto& [jump, t] : *tables) for (const ProgramRange& r : t.spans) map.mark(r.address, r.size, kTable);
    for (const auto& [jump, t] : w.tables) if (!t.open) s.tables.try_emplace(jump, t);
    for (uint32_t to : w.calls) goes_to(w.section, to, Found::call, sure);
    for (uint32_t to : w.tails) goes_to(w.section, to, Found::tail, sure);
    // A far `jmp` to a stack frame goes to another function, as the last thing that this one does. Any other place it goes to is part of this one, until something else says what it is.
    for (const auto& [jump, to] : w.targets) if (!map.at(jump).is(isa::kCall) && opens_a_frame(map, map.fold(to))) goes_to(w.section, to, Found::tail, sure);
    s.walks.insert_or_assign(address, std::move(w));
}

// What r8 to r14 hold where a function begins that others only jump to: the tail of a function that became one of its own still knows what the function had loaded. A function that is called knows nothing.
std::vector<std::map<uint32_t, Kept>> Discovery::kept_on_entry() const {
    std::vector<std::map<uint32_t, Kept>> out(sections.size());
    std::vector<std::set<uint32_t>> called(sections.size());
    for (uint32_t i = 0; i < sections.size(); ++i) for (const auto& [address, w] : sections[i].walks) {
        for (const auto& [to, kept] : w.learned.exits) {
            const auto [at, fresh] = out[i].try_emplace(to, kept);
            if (!fresh) meet_kept(at->second, kept);
        }
        uint32_t section = 0, at = 0;
        for (uint32_t to : w.calls) if (locate(i, to, &section, &at)) called[section].insert(at);
        for (const auto& [jump, t] : w.handlers) called[i].insert(t.targets.begin(), t.targets.end());
    }
    for (uint32_t i = 0; i < sections.size(); ++i) std::erase_if(out[i], [&](const auto& e) { return !e.second.known || called[i].count(e.first); });
    return out;
}

bool Discovery::follow_again() {
    struct Again { uint32_t section, address; Kept kept; };
    std::vector<Again> todo;
    const std::vector<std::map<uint32_t, Kept>> kept = kept_on_entry();
    for (uint32_t i = 0; i < sections.size(); ++i) {
        Section& s = sections[i];
        for (const auto& [address, w] : s.walks) {
            bool through = false;                                // the beginning of another function
            if (!w.starts.empty()) for (auto f = s.fresh.lower_bound(*w.starts.begin()); f != s.fresh.end() && *f <= *w.starts.rbegin() && !through; ++f) through = *f != address && w.starts.count(*f);
            for (auto t = s.gone.begin(); t != s.gone.end() && !through; ++t) through = w.tails.count(*t) != 0;
            const auto at = kept[i].find(address);
            const Kept now = at == kept[i].end() ? Kept{} : at->second;
            bool other = !(now == w.kept);
            if (other && !through) {                             // each can change the others' for a while
                unsigned& times = s.again[address];
                other = times < 4;
                times += other;
            }
            if (through || other) todo.push_back({i, address, now});
        }
        s.fresh.clear();
        s.gone.clear();
    }
    for (const Again& a : todo) if (sections[a.section].entries.count(a.address)) commit(follow(a.section, a.address, a.kept));
    return !todo.empty();
}

void Discovery::settle() {
    for (;;) {
        while (!queue_.empty()) {
            const auto [section, address] = queue_.front();
            queue_.pop_front();
            if (sections[section].entries.count(address)) commit(follow(section, address, {}));
        }
        if (follow_again()) continue;
        if (!split(*this)) break;
    }
}

// The SH-4 enters its handlers at three distances from VBR. The SH-2 reads addresses there: 128 of them, where the second and the fourth are stack pointers.
bool Discovery::vectors() {
    std::set<std::pair<uint32_t, uint32_t>> bases;
    for (uint32_t i = 0; i < sections.size(); ++i) for (const auto& [address, w] : sections[i].walks) for (uint32_t v : w.learned.vbr) bases.insert({i, v});
    bool any = false;
    uint32_t section = 0, at = 0;
    for (const auto& [from, vbr] : bases) {
        if (program.profile == Profile::sh4) {
            for (uint32_t distance : {0x100u, 0x400u, 0x600u}) if (locate(from, vbr + distance, &section, &at)) any |= guess(section, at, Found::vector, 0);
            continue;
        }
        for (uint32_t n = 0; n < 128; ++n) {
            if (n == 1 || n == 3) continue;
            uint32_t handler = 0;
            for (uint32_t i = 0; i < sections.size() && !handler; ++i) {
                const SectionMap& map = *sections[i].map;
                const uint32_t place = map.fold(vbr + 4 * n);
                if ((i == from || program.sections[i].resident) && map.holds(place, 4)) handler = map.word(place);
            }
            if (handler && locate(from, handler, &section, &at)) any |= guess(section, at, Found::vector, 0);
        }
    }
    return any;
}

// Functions behind a table that a call reads, and those that a program calls in the place of several others.
bool Discovery::handlers() {
    std::set<std::pair<uint32_t, uint32_t>> all = maybe_;
    for (uint32_t i = 0; i < sections.size(); ++i) for (const auto& [address, w] : sections[i].walks) for (const auto& [jump, t] : w.handlers) for (uint32_t to : t.targets) all.insert({i, to});
    bool any = false;
    for (const auto& [section, at] : all) any |= guess(section, at, Found::pointer, 0);
    return any;
}

void Discovery::run() {
    known();
    settle();
    for (bool last = false;;) {
        if (vectors() || handlers() || pointers() || gaps() || taken()) { settle(); last = false; continue; }
        if (last) break;
        // What was refused may be good now that its neighbours are known.
        last = true;
        bool any = false;
        for (Section& s : sections) { any |= !s.rejected.empty(); s.rejected.clear(); }
        if (!any) break;
    }
    report_problems();
}

void Discovery::report_problems() {
    static constexpr const char* how[] = {"the entry point", "this function, which the program or the configuration names,", "this function, which is called,", "this code, which a function jumps to,", "this handler",
                                          "this function, which a pointer names,", "this code"};
    for (const Section& s : sections) for (const auto& [address, w] : s.walks) {
        const Entry& e = s.entries.at(address);
        if (!e.sure) continue;
        std::string who = e.name.empty() ? how[size_t(e.found)] : e.name;
        std::set<std::pair<uint32_t, std::string>> said;
        for (const Walk::Bad& b : w.bad) if (said.insert({b.at, b.why}).second) {
            char where[24];
            std::snprintf(where, sizeof where, " (%08X)", unsigned(b.at));
            problems_.add(address, who + (b.at == address && w.starts.empty() ? " is no code: " : " runs into ") + b.why + where);
        }
    }
}

}  // namespace nue::legacy::sh::recomp::discovery
