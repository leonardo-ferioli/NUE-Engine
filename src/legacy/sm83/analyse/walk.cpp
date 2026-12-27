#include "analyse/walk.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::sm83::recomp {

std::string hex(unsigned value, unsigned digits) {
    char text[16];
    std::snprintf(text, sizeof text, "%0*X", int(digits), value);
    return text;
}
std::string name(const Location& where) { return hex(where.bank, 2) + ":" + hex(where.address, 4); }

Walk::Walk(const Config& config, const RomView& rom, Graph& graph, const WalkLimits& limits)
    : config_(config), rom_(rom), graph_(graph), limits_(limits), routines_(config, rom), tables_(rom, graph) {}

State Walk::nothing_known(const Location& where) const {
    State x;
    const uint32_t id = fresh_at(where);
    for (unsigned n = 0; n < x.r.size(); ++n) x.r[n] = some(id | n);
    for (unsigned n = 0; n < x.mapper.size(); ++n) x.mapper[n] = some(id | (kMapperSlot + n));
    x.push({some(id | kStackSlot), some(id | (kStackSlot + 1)), true});
    return x;
}

void Walk::begin(const Location& where, Found how, Level level, const State& x) {
    graph_.root(where, how, level);
    arrive(where, x);
}

// ---- heads
void Walk::again(const Location& at) {
    const auto i = heads_.find(at);
    if (i == heads_.end() || i->second.open) return;
    i->second.open = true;
    queue_.push_back(at);
}

void Walk::arrive(const Location& at, State x) {
    show(rom_, x, at);
    const uint64_t key = hash(x);
    const auto [i, added] = heads_.try_emplace(at);
    Head& h = i->second;
    if (added) {
        const Node* n = graph_.find(at);
        if (n && n->decoded && n->head != at) again(graph_.take_over(at));           // in the middle of a line: that one ends here now, and what it knows counts here too
    }
    if (std::find(h.seen.begin(), h.seen.end(), key) != h.seen.end()) return;
    const bool first = h.seen.empty(), by_itself = h.seen.size() < limits_.states;
    if (by_itself) h.seen.push_back(key);
    if (first) {
        h.state = std::move(x);
        again(at);
        return;
    }
    State together = h.state;
    join(together, x, joined_at(at), rom_);
    const bool less = !(together == h.state);
    if (less && h.open && by_itself) probes_.push_back({at, h.state});               // nobody has gone on with it yet
    if (by_itself) probes_.push_back({at, std::move(x)});
    if (!less) return;
    h.state = std::move(together);
    again(at);
}

void Walk::drain() {
    for (;;) {
        forget();
        if (!queue_.empty()) {
            const Location at = queue_.front();
            queue_.pop_front();
            const auto h = heads_.find(at);
            if (h == heads_.end() || !h->second.open) continue;
            h->second.open = false;
            run(at, h->second.state, true);
        } else if (!probes_.empty()) {
            Probe p = std::move(probes_.back());
            probes_.pop_back();
            if (heads_.count(p.at)) run(p.at, std::move(p.state), false);
        } else return;
    }
}

void Walk::forget() { for (const Location& l : graph_.take_erased()) heads_.erase(l); }
void Walk::swept() {
    forget();
    tables_.sweep(*this);
}
void Walk::refuse(const Location& at) {
    graph_.reject(at);
    forget();
}

// ---- one line
void Walk::run(const Location start, State x, bool send) {
    Line line;
    Location at = start;
    for (bool first = true;; first = false) {
        if (!first && heads_.count(at)) {
            if (send) arrive(at, std::move(x));
            return;
        }
        const Node* node = graph_.find(at);
        if (!node) return;
        if (!node->decoded) {
            if (!decode(at, start, x)) return;
            node = graph_.find(at);
        } else if (node->head != start) {
            if (!first) {                                          // another line goes through here
                arrive(at, std::move(x));
                return;
            }
            graph_.take_over(at);
        }
        const isa::Instruction i = node->instruction;
        ++line.since_push;
        ++line.since_constant;
        line.shown = shown_bank(rom_, x, at.window);
        const unsigned last = unsigned(at.address) + i.length - 1;
        if (last >> 14 != at.window && (at.window == 1 || shown_bank(rom_, x, 1) < 0)) {
            note({at, at}, false, at.window == 1 ? "its last bytes are in memory" : "its last bytes are at 4000, and nobody knows which bank is there");
            return;
        }
        const Location before = at;
        bool on = false;
        if (i.flags & isa::kIndirect) {
            pushed_return(at, x, line, send);
            if (graph_.find(at)) indirect({at, at}, x.r[reg::h], x.r[reg::l], x, Found::jump, send, &line);
        } else if (i.flags & isa::kReturn) on = come_back(at, i, x, line, send);
        else if (i.flags & isa::kCall) on = call(at, i, x, line, send);
        else if (i.flags & isa::kJump) on = jump(at, i, x, line, send);
        else on = plain(at, i, x, line, send);
        if (!on) return;
        // It jumped back into its own line. From there on that is another line, which has been queued with what the jump knew, and this one is walked again up to there.
        const Node* const done = graph_.find(before);
        if (!done || done->head != start) return;
    }
}

bool Walk::decode(const Location& at, const Location& start, const State& x) {
    const bool weak = graph_.find(at)->level <= Level::weak;
    const Held held = graph_.held(at);
    if (graph_.refuses(at) || (weak && held != Held::nothing)) {
        refuse(at);
        return false;
    }
    if (held == Held::given) {                                     // the configuration says that these bytes are data
        graph_.drop(at);
        forget();
        return false;
    }
    if (held == Held::table) tables_.end_before(at);
    const int other = shown_bank(rom_, x, 1);
    const isa::Instruction i = rom_.decode(at, other);
    if (!(i.flags & isa::kExists)) {
        refuse(at);
        return false;
    }
    graph_.decode(at, i, start);
    if ((i.opcode == 0x01 || i.opcode == 0x11 || i.opcode == 0x21) && sensible(i.operand)) {
        const unsigned window = i.operand >> 14;
        const int bank = window == at.window ? int(at.bank) : window == 0 ? 0 : other;
        if (bank >= 0) graph_.points_to(at, {uint8_t(window), uint16_t(bank), i.operand});
    }
    return true;
}

bool Walk::next(Location& at, uint16_t address, State& x, const Line& line, Strength strength, bool send) {
    if (!graph_.find(at)) return false;
    const Location here = at;
    const unsigned window = address >> 14;
    if (window == here.window) {
        const int now = shown_bank(rom_, x, window);
        if (now >= 0 && now != line.shown && now != here.bank) {   // the ground was changed under the program: it goes on at the same address of another bank
            const bool good = go(here, {here.window, uint16_t(now), address}, Found::jump, Strength::guess, x, send);
            note({here, here}, good, "bank " + hex(unsigned(now), 2) + " takes the place of the one that it runs from, and there is no code behind it");
            return false;
        }
        at = {here.window, here.bank, address};
        return graph_.link(here, {at, Found::jump, strength, true});
    }
    if (window == 1) {
        bool good = false;
        for (uint16_t bank : shown_banks(rom_, x)) good = go(here, {1, bank, address}, Found::jump, Strength::guess, x, send, true) || good;
        note({here, here}, good, "it goes on at 4000, and nobody knows which bank is there");
    } else note({here, here}, false, "it goes on in memory, behind the end of the ROM");
    return false;
}

Sight Walk::sight(const Location& at, const State& x) const {
    const int low = at.window == 0 ? int(at.bank) : std::max(shown_bank(rom_, x, 0), 0), high = at.window == 1 ? int(at.bank) : shown_bank(rom_, x, 1);
    return {rom_, {int16_t(low), int16_t(high)}, fresh_at(at)};
}

// ---- edges
bool Walk::go(const Location& from, const Location& to, Found how, Strength strength, const State& x, bool send, bool next) {
    if (!rom_.inside(to) || (strength == Strength::guess && !plausible(to))) return false;
    if (!graph_.link(from, {to, how, strength, next})) return false;
    if (graph_.refuses(to)) {
        refuse(to);
        return false;
    }
    if (send || !heads_.count(to)) arrive(to, x);
    return true;
}

bool Walk::plausible(const Location& where) const {
    if (!rom_.inside(where)) return false;
    Location at = where;
    for (unsigned n = 0, nothing = 0; n < 32; ++n) {
        if (graph_.decoded(at)) return true;
        if (graph_.held(at) != Held::nothing || (at.address >= 0x0104 && at.address < 0x0150)) return false;
        for (unsigned before = 1; before < 3; ++before) {          // inside of an instruction that is certain
            if ((at.address & 0x3FFFu) < before) break;
            const Node* other = graph_.find({at.window, at.bank, uint16_t(at.address - before)});
            if (other && other->decoded && other->instruction.length > before && other->level > Level::weak) return false;
        }
        const isa::Instruction i = rom_.decode(at);
        if (!(i.flags & isa::kExists)) return false;
        const Location behind{at.window, at.bank, i.next()};
        // What fills a ROM where there is nothing: FF, which is RST 38, or 00.
        if (i.opcode == 0xFF && (n == 0 || (behind.address >> 14 == at.window && rom_.byte(behind) == 0xFF))) return false;
        nothing = i.opcode == 0 ? nothing + 1 : 0;
        if (nothing == 8) return false;
        if ((unsigned(at.address) + i.length - 1) >> 14 != at.window) return true;
        const bool always = !(i.flags & isa::kConditional);
        // Behind a CALL there can be its arguments, and behind a write to the mapper another bank.
        if (always && (i.flags & (isa::kReturn | isa::kIndirect | isa::kCall))) return true;
        if (at.window == 1 && i.opcode == 0xEA && rom_.selected_by(i.operand) != Register::none) return true;
        if (always && (i.flags & isa::kJump)) {
            if (i.target() >> 14 != at.window) return true;
            at.address = i.target();
        } else if (behind.address >> 14 != at.window) return true;
        else at = behind;
    }
    return true;
}

// ---- what is left open
void Walk::note(const Origin& origin, bool good, const std::string& why) {
    Note& n = notes_[{origin.jump, origin.site}];
    n.good = n.good || good;
    if (n.why.empty()) n.why = why;
}

std::vector<Unresolved> Walk::unresolved() const {
    std::map<Location, std::string> list;
    for (auto i = notes_.begin(); i != notes_.end();) {
        const Location jump = i->first.first;
        const Note* open = nullptr;
        Location site;
        unsigned more = 0;
        for (; i != notes_.end() && i->first.first == jump; ++i) {
            if (i->second.good || !graph_.decoded(i->first.second) || settled_.count(i->first)) continue;
            if (open) ++more;
            if (open && i->first.second != jump) continue;         // the jump itself has the first word
            open = &i->second;
            site = i->first.second;
        }
        if (!open || !graph_.decoded(jump)) continue;
        std::string why = open->why;
        if (site != jump) why += " (when it comes from " + name(site) + (more ? " and " + std::to_string(more) + " other places)" : std::string(")"));
        list[jump] = why;
    }
    for (const Location& l : graph_.ran_into()) if (graph_.decoded(l)) list.try_emplace(l, "it goes on into bytes that are no instruction");
    std::vector<Unresolved> out;
    for (auto& [where, why] : list) out.push_back({where, why});
    return out;
}

}  // namespace nue::legacy::sm83::recomp
