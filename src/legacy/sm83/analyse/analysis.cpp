// The analysis from the outside: where to begin, in which order guesses are tried, and what comes out. How each part works: README.md.
#include "analyse/analysis.hpp"
#include "analyse/memory.hpp"
#include "analyse/walk.hpp"

#include <deque>

namespace nue::legacy::sm83::recomp {
namespace {

// Certain things first, then one guess at a time, each with everything that follows from it.
void settle(Graph& graph, Walk& walk) {
    for (;;) {
        walk.drain();
        if (graph.sweep()) walk.swept();
        else if (!walk.pointers().explore(walk) && !walk.tables().read(walk)) return;
    }
}

State at_power_on(const Walk& walk, const RomView& rom, const Location& where) {
    State x = walk.nothing_known(where);
    const Registers r = rom.power_on();
    x.mapper = {number(unsigned(r.low)), number(unsigned(r.high)), number(unsigned(r.mode))};
    x.ime = 0;
    return x;
}

// ---- where code begins
void begin_at_vectors(const RomView& rom, Graph& graph, Walk& walk) {
    const Location start = at(0, 0x0100);
    walk.begin(start, Found::entry, Level::given, at_power_on(walk, rom, start));
    walk.drain();                                                  // a handler that is not there can be the middle of another routine: that one first
    for (unsigned v = 0x40; v <= 0x60; v += 8) {
        const Location where = at(0, uint16_t(v));
        if (graph.held(where) != Held::nothing || !walk.plausible(where)) continue;              // filled with 00 or FF: nobody wants that interrupt
        State x = walk.nothing_known(where);
        x.ime = 0;
        walk.begin(where, Found::entry, Level::firm, x);
        walk.drain();
    }
    if (rom.mapper() != Mapper::mbc1_multi) return;
    for (uint16_t game = 0x10; game < rom.banks(); game = uint16_t(game + 0x10)) {              // each game of such a cartridge begins like a cartridge
        const Location where{0, game, 0x0100};
        if (!walk.plausible(where)) continue;
        State x = at_power_on(walk, rom, where);
        x.mapper[size_t(Register::high)] = number(unsigned(game) >> 4);
        x.mapper[size_t(Register::mode)] = number(1);
        walk.begin(where, Found::entry, Level::weak, x);
    }
}

// Somebody says that code is there. False when it cannot be.
bool named(const RomView& rom, Graph& graph, Walk& walk, Problems& problems, const Location& where, Found how, const std::string& what, const Location& blame) {
    if (!rom.inside(where)) problems.add(blame, what + " outside of the ROM");
    else if (!(rom.decode(where).flags & isa::kExists)) problems.add(blame, what + " that is no instruction: " + hex(rom.byte(where), 2));
    else if (graph.held(where) == Held::given) problems.add(blame, what + " inside of what the configuration calls data");
    else {
        walk.begin(where, how, Level::given, walk.nothing_known(where));
        return true;
    }
    return false;
}

void hold_data(const Config& config, const RomView& rom, Graph& graph, Walk& walk, Problems& problems) {
    for (const Data& d : config.data) {
        if (rom.inside(d.where)) graph.hold(d.where, d.size, Held::given);
        else problems.add(d.where, "[[data]] outside of the ROM");
    }
    for (const Table& t : config.tables) {
        if (!rom.inside(t.where) || (t.where.address & 0x3FFFu) + size_t(t.entries) * 2 > 0x4000) {
            problems.add(t.where, "a table outside of the ROM");
            continue;
        }
        graph.hold(t.where, t.entries * 2, Held::given);
        walk.tables().given(t);
    }
}

void begin_at_tables(const Config& config, const RomView& rom, Graph& graph, Walk& walk, Problems& problems) {
    for (const Table& t : config.tables) {
        if (!rom.inside(t.where) || (t.where.address & 0x3FFFu) + size_t(t.entries) * 2 > 0x4000) continue;
        for (unsigned n = 0; n < t.entries; ++n) {
            const Location low{t.where.window, t.where.bank, uint16_t(t.where.address + 2 * n)}, high{low.window, low.bank, uint16_t(low.address + 1)};
            const uint16_t to = uint16_t(rom.byte(high) << 8 | rom.byte(low));
            const std::string what = "entry " + std::to_string(n) + " of a table, " + hex(to, 4) + ",";
            if (to >= 0x8000) { problems.add(t.where, what + " is not in the ROM"); continue; }
            const uint16_t bank = to < 0x4000 ? uint16_t(t.where.window == 0 ? t.where.bank : 0) : t.target_bank >= 0 ? uint16_t(t.target_bank) : t.where.bank;
            named(rom, graph, walk, problems, at(bank, to), Found::table, what, t.where);
        }
    }
}

// A symbol file names data as well. One that would be code is taken for it, after everything that is known by other means, so that it cannot be in the middle of that.
void begin_at_symbols(const Config& config, const RomView& rom, Graph& graph, Walk& walk) {
    for (const Entry& e : config.entries) {
        if (e.from != EntryFrom::symbol || !rom.inside(e.where) || graph.decoded(e.where) || graph.covered(e.where) || !walk.plausible(e.where)) continue;
        walk.begin(e.where, Found::symbol, Level::weak, walk.nothing_known(e.where));
        settle(graph, walk);
    }
}

// ---- what comes out
// Goes through everything again in the order in which a reader would: from each group of roots, first where control goes for sure, then where a guess leads. The first way to a place is the one that is told.
void tell(const Graph& graph, const std::vector<Root>& roots, Analysis& a) {
    struct Way { Location to; Found how; };
    std::deque<Way> sure, guessed;
    for (const Root& r : roots) {
        sure.push_back({r.where, r.how});
        if (graph.decoded(r.where)) a.entries.insert(r.where);
    }
    while (!sure.empty() || !guessed.empty()) {
        std::deque<Way>& from = sure.empty() ? guessed : sure;
        const Way way = from.front();
        from.pop_front();
        Location at = way.to;
        for (bool on = true; on;) {
            const Node* const n = graph.find(at);
            if (!n || !n->decoded || !a.code.try_emplace(at, Site{n->instruction, way.how}).second) break;
            on = false;
            for (const Edge& e : n->out) {
                if (!e.next && graph.decoded(e.to)) a.entries.insert(e.to);
                if (e.next && e.strength != Strength::guess) {
                    at = e.to;
                    on = true;
                } else (e.strength == Strength::guess ? guessed : sure).push_back({e.to, e.next ? way.how : e.how});
            }
        }
    }
}

}  // namespace

Analysis analyse(const Config& config, Problems& problems) {
    Analysis a;
    if (config.rom.size() < 0x8000 || config.rom.size() % 0x4000 || config.rom.size() / 0x4000 > 512) {
        problems.add({}, "the ROM has no size that a cartridge can have");
        return a;
    }
    const RomView rom(config.rom);
    Graph graph(rom);
    Walk walk(config, rom, graph);

    hold_data(config, rom, graph, walk, problems);
    begin_at_vectors(rom, graph, walk);
    for (const Entry& e : config.entries) {
        if (e.from == EntryFrom::configured) named(rom, graph, walk, problems, e.where, Found::configured, "an entry", e.where);
        if (e.from == EntryFrom::trace) named(rom, graph, walk, problems, e.where, Found::trace, "a place that a trace has", e.where);
    }
    begin_at_tables(config, rom, graph, walk, problems);
    follow_memory(config, walk, problems);
    settle(graph, walk);
    begin_at_symbols(config, rom, graph, walk);

    // What the tool finds by itself, what the configuration adds, what only a name says.
    std::vector<Root> groups[3];
    for (const Root& r : graph.roots()) groups[r.how == Found::entry ? 0 : r.how == Found::symbol ? 2 : 1].push_back(r);
    std::vector<Root> start;
    for (const Root& r : groups[0]) if (r.where == at(0, 0x0100)) start.push_back(r);
    tell(graph, start, a);
    if (a.code.size() < 16) problems.add(at(0, 0x0100), "only " + std::to_string(a.code.size()) + " instructions follow from here: this is no program, or it begins in a way that the tool does not understand");
    for (const std::vector<Root>& group : groups) tell(graph, group, a);

    for (const Entry& e : config.entries) if (!e.name.empty()) a.names.try_emplace(e.where, e.name);
    a.tables = walk.tables().found();
    a.unresolved = walk.unresolved();
    return a;
}

}  // namespace nue::legacy::sm83::recomp
