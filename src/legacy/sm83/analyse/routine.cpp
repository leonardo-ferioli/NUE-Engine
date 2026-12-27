#include "analyse/routine.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace nue::legacy::sm83::recomp {
namespace {

// Follows one routine. Every condition makes two ways; a way ends where it leaves the routine, or where nothing new comes of going round a loop once more.
class Follower {
public:
    Follower(const Config& config, const RomView& rom, const RoutineLimits& limits) : config_(config), rom_(rom), limits_(limits) {}
    Summary follow(const Location& entry);

private:
    struct Frame { Location site, after; State before; };          // a CALL on the way that has not come back
    struct Seen { Location at; size_t calls; State state; };
    struct Way {
        Location at;
        State state;
        std::vector<Frame> calls;
        std::vector<Seen> seen;                                    // the places that this way jumped to
        std::vector<Location> jumps;                               // the JP and JR that it took
        bool compared = false;                                     // the zero flag says whether `with` was `number`
        Value with;
        uint8_t number = 0;
    };
    struct Exit { State state; int arguments; bool any; };         // any: some number of them

    bool instruction(Way& w);                                      // false: this way is at its end
    bool arrive(Way& w, const Location& to);
    bool jump(Way& w, uint16_t to);
    bool call(Way& w, uint16_t to, const Location& next);
    bool leave(Way& w, const Value& high, const Value& low, bool here);
    bool came_back(Way& w);
    bool fail(Way& w);
    void give_up(const Way& w);
    void record(const Way& w, const Value& high, const Value& low);
    void exit(const Way& w);
    void finish(const Location& entry);
    Sight sight(const Way& w) const;

    const Config& config_;
    const RomView& rom_;
    const RoutineLimits limits_;
    unsigned steps_ = 0;
    std::vector<Way> ways_;
    std::set<std::pair<Location, uint64_t>> done_;                 // where a way arrived, with what: another one that is the same finds nothing new
    std::vector<Exit> exits_;
    std::set<int> terminators_, moved_on_;                         // moved_on_: arguments that a way had skipped when it was given up
    Summary summary_;
};

State at_entry() {
    State x;
    x.symbolic = true;
    Expression e;
    const Base bases[] = {Base::bc, Base::de, Base::hl};
    for (unsigned p = 0; p < 3; ++p) {
        e.base = bases[p];
        x.set_pair(p * 2, e);
    }
    x.r[reg::a] = some(reg::a + 1);
    for (Value& v : x.mapper) v.kind = Value::Kind::kept;
    e.base = Base::caller;
    x.push({half(e, true), half(e, false), true});
    x.ime = kKept;
    return x;
}

Sight Follower::sight(const Way& w) const {
    int other = kUnknownBank;
    if (w.at.window == 1) other = w.at.bank;
    else if (std::all_of(w.state.mapper.begin(), w.state.mapper.end(), [](const Value& v) { return v.kind == Value::Kind::kept; }) && rom_.banks() > 2) other = kCallersBank;
    else other = shown_bank(rom_, w.state, 1);
    return {rom_, {int16_t(w.at.window == 0 ? w.at.bank : 0), int16_t(other)}, fresh_at(w.at)};
}

Summary Follower::follow(const Location& entry) {
    Way first;
    first.at = entry;
    first.state = at_entry();
    ways_.push_back(std::move(first));
    while (!ways_.empty()) {
        Way w = std::move(ways_.back());
        ways_.pop_back();
        while (steps_ < limits_.steps && instruction(w)) {}
        if (steps_ >= limits_.steps) give_up(w);
    }
    finish(entry);
    return std::move(summary_);
}

bool Follower::instruction(Way& w) {
    ++steps_;
    const isa::Instruction i = rom_.decode(w.at);
    if (!(i.flags & isa::kExists) || (unsigned(w.at.address) + i.length - 1) >> 14 != w.at.window) return fail(w);
    const bool conditional = (i.flags & isa::kConditional) != 0;
    Location next{w.at.window, w.at.bank, i.next()};

    if (!(i.flags & (isa::kJump | isa::kCall | isa::kReturn))) {
        w.compared = i.opcode == 0xFE || i.opcode == 0xA7 || i.opcode == 0xB7;                       // CP n8, AND A,A, OR A,A
        w.with = w.state.r[reg::a];
        w.number = i.opcode == 0xFE ? uint8_t(i.operand) : uint8_t(0);
        Write out;
        step(sight(w), w.state, i, &out);
        const Register which = out.there && out.known && out.address < 0x8000 ? rom_.selected_by(out.address) : Register::none;
        if (which != Register::none) {
            w.state.mapper[size_t(which)] = out.value;
            const int bank = shown_bank(rom_, w.state, w.at.window);
            if (bank >= 0) next.bank = uint16_t(bank);             // it goes on in another bank, at the same address
            else if (w.at.window == 1) return fail(w);
        }
        if (next.address >> 14 != w.at.window) return fail(w);
        w.at = next;
        return true;
    }

    if (conditional) {
        if (ways_.size() >= limits_.ways) return fail(w);
        const unsigned condition = i.opcode >> 3 & 3;              // NZ Z NC C
        Way other = w;                                             // the one that goes on in the line
        if (w.compared && condition < 2) {
            decide(condition == 0 ? other.state : w.state, condition == 0 ? w.state : other.state, w.with, w.number, fresh_at(w.at));
            // The byte that ends a text behind the CALL is the one that it is compared with.
            if (w.with.kind == Value::Kind::loaded && w.with.e.base == Base::caller) terminators_.insert(w.number);
        }
        if (next.address >> 14 == next.window) {
            other.at = next;
            ways_.push_back(std::move(other));
        }
    }
    if (i.flags & isa::kIndirect) return leave(w, w.state.r[reg::h], w.state.r[reg::l], true);
    if (i.flags & isa::kCall) return call(w, i.target(), next);
    if (i.flags & isa::kJump) {
        if (std::find(w.jumps.begin(), w.jumps.end(), w.at) == w.jumps.end()) w.jumps.push_back(w.at);
        return jump(w, i.target());
    }
    if (i.opcode == 0xD9) w.state.ime = 1;                         // RETI
    if (w.state.odd) return fail(w);
    if (w.state.stack.empty()) {                                   // to whoever called the caller, or to a stack that was made by hand
        if (w.state.lost) summary_.known = false;
        else exit(w);
        return false;
    }
    const Slot top = w.state.pop(0);
    return leave(w, top.high, top.low, true);
}

bool Follower::arrive(Way& w, const Location& to) {
    for (Seen& s : w.seen) {
        if (s.at != to || s.calls != w.calls.size()) continue;
        State together = s.state;
        join(together, w.state, joined_at(to), rom_);
        if (together == s.state) return false;                     // round and round: the ways out of the loop have been taken with this already
        s.state = together;
        w.state = std::move(together);
        w.at = to;
        return true;
    }
    if (!done_.insert({to, hash(w.state) * 31 + w.calls.size()}).second) return false;
    w.seen.push_back({to, w.calls.size(), w.state});
    w.at = to;
    return true;
}

bool Follower::jump(Way& w, uint16_t to) {
    const unsigned window = to >> 14;
    if (window == w.at.window) return arrive(w, {w.at.window, w.at.bank, to});
    if (window == 0) return arrive(w, {0, 0, to});
    if (window == 1) record(w, number(to >> 8), number(to));
    return came_back(w);
}

bool Follower::call(Way& w, uint16_t to, const Location& next) {
    const unsigned window = to >> 14;
    if (window == 1 && w.at.window == 0) record(w, number(to >> 8), number(to));
    if (window > 1 || window > w.at.window || w.calls.size() >= limits_.calls) {
        clobber(w.state, fresh_at(w.at));
        w.at = next;
        return next.address >> 14 == next.window || fail(w);
    }
    const Location routine{uint8_t(window), window == w.at.window ? w.at.bank : uint16_t(0), to};
    for (const InlineArguments& a : config_.inline_arguments) {
        if (!(a.routine == routine)) continue;
        clobber(w.state, fresh_at(w.at));
        w.at = {next.window, next.bank, uint16_t(next.address + a.bytes)};
        return w.at.address >> 14 == w.at.window || fail(w);
    }
    w.calls.push_back({w.at, next, w.state});
    w.state.push({number(next.address >> 8), number(next.address), true});
    return arrive(w, routine);
}

// Control goes to (high, low), by a RET or a JP HL. `here`: by the one that the way is at, and not by one of somebody whom that jumped to.
bool Follower::leave(Way& w, const Value& high, const Value& low, bool here) {
    const Expression e = word(high, low);
    if (e.base == Base::caller) {
        const int bytes = int16_t(e.offset);
        if (here) exit(w);
        if (e.scale || bytes >= 0) exits_.push_back({w.state, bytes, e.scale != 0});
        return false;
    }
    if (!e.number()) {
        record(w, high, low);
        return came_back(w);
    }
    // Back from a call on the way, perhaps past arguments, perhaps past calls that were dropped from the stack.
    for (size_t n = w.calls.size(); n-- > 0;) {
        const Location after = w.calls[n].after;
        if (e.offset < after.address || e.offset - after.address > 16) continue;
        w.calls.erase(w.calls.begin() + std::ptrdiff_t(n), w.calls.end());
        w.seen.erase(std::remove_if(w.seen.begin(), w.seen.end(), [&](const Seen& s) { return s.calls > n; }), w.seen.end());
        return arrive(w, {after.window, after.bank, e.offset});
    }
    return jump(w, e.offset);
}

// Somebody unknown was jumped to. He does what he likes, and returns.
bool Follower::came_back(Way& w) {
    clobber(w.state, fresh_at(w.at));
    if (w.state.odd) return fail(w);
    if (w.state.stack.empty()) {
        if (w.state.lost) summary_.known = false;
        return false;
    }
    const Slot top = w.state.pop(0);
    return leave(w, top.high, top.low, false);
}

// This way cannot be followed. If that is inside of a call, then the call is what nobody understands, and it is taken for one that returns.
bool Follower::fail(Way& w) {
    if (w.calls.empty()) {
        give_up(w);
        return false;
    }
    Frame f = std::move(w.calls.back());
    w.calls.pop_back();
    w.seen.erase(std::remove_if(w.seen.begin(), w.seen.end(), [&](const Seen& s) { return s.calls > w.calls.size(); }), w.seen.end());
    w.state = std::move(f.before);
    clobber(w.state, fresh_at(f.site));
    if (f.after.address >> 14 != f.after.window) return fail(w);
    return arrive(w, f.after);
}

void Follower::give_up(const Way& w) {
    summary_.known = false;
    for (const Slot& s : w.state.stack) {                          // it had put back where it returns to: that much is known
        const Expression e = word(s.high, s.low);
        if (e.base == Base::caller && e.scale == 0 && int16_t(e.offset) > 0) moved_on_.insert(int16_t(e.offset));
    }
}

void Follower::record(const Way& w, const Value& high, const Value& low) {
    for (const Transfer& t : summary_.transfers) if (t.at == w.at && t.high == high && t.low == low && t.state.mapper == w.state.mapper) return;
    if (summary_.transfers.size() >= limits_.transfers) return;
    Transfer t{w.at, high, low, w.state, w.jumps};
    t.state.stack.clear();
    for (const Frame& f : w.calls) t.through.push_back(f.site);
    t.through.push_back(w.at);
    summary_.transfers.push_back(std::move(t));
}

void Follower::exit(const Way& w) {
    summary_.exits.insert({w.at, w.at});
    for (const Location& l : w.jumps) summary_.exits.insert({l, w.at});
    for (const Frame& f : w.calls) summary_.exits.insert({f.site, w.at});
}

void Follower::finish(const Location& entry) {
    Summary& s = summary_;
    s.returns = !exits_.empty() || !s.known;

    bool any = false;
    std::set<int> bytes = moved_on_;
    for (const Exit& e : exits_) {
        any = any || e.any;
        bytes.insert(e.arguments);
    }
    if (any || bytes.size() > 1) {
        s.arguments = -1;
        if (terminators_.size() == 1) s.terminator = *terminators_.begin();
    } else if (!bytes.empty()) s.arguments = *bytes.begin();

    if (exits_.empty()) s.after = at_entry();
    else {
        s.after = exits_[0].state;
        s.after.stack.clear();
        for (size_t n = 1; n < exits_.size(); ++n) {
            State& more = exits_[n].state;
            more.stack.clear();
            const std::array<Value, 3> mapper = s.after.mapper;
            join(s.after, more, joined_at(entry), rom_);
            for (size_t k = 0; k < mapper.size(); ++k) {           // a way that leaves the bank alone, since it is there already or there is nothing to do, takes nothing from the one that selects it
                if (mapper[k].kind == Value::Kind::kept) s.after.mapper[k] = more.mapper[k];
                else if (more.mapper[k].kind == Value::Kind::kept) s.after.mapper[k] = mapper[k];
            }
        }
    }
    s.after.stack.clear();
    if (!s.known) {
        const std::array<Value, 3> mapper = s.after.mapper;
        clobber(s.after, fresh_at(entry));
        s.after.mapper = mapper;
    }
}

}  // namespace

const Summary& Routines::of(const Location& entry) {
    const auto [i, added] = known_.try_emplace(entry);
    if (added) i->second = Follower(config_, rom_, limits_).follow(entry);
    return i->second;
}

}  // namespace nue::legacy::sm83::recomp
