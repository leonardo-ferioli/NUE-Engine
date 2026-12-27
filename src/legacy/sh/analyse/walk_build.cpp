// A whole function: follow it, find out what the registers hold, resolve the jumps through them, follow what that opened, and so on until nothing is new.
#include "analyse/tables.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {
namespace {

// The jumps through registers.
class Resolver final : public Constants::Observer {
public:
    Resolver(const SectionMap& map, const Surroundings& around, Walk& walk, Walker& walker, const Constants& constants) : map_(map), around_(around), walk_(walk), walker_(walker), constants_(constants) {}

    void instruction(const State& s, const Instruction& i, const Instruction* branch) override {
        if (branch || !i.is(isa::kIndirect)) return;
        const uint32_t a = i.address;
        const bool call = i.is(isa::kCall), relative = i.op == Op::braf || i.op == Op::bsrf;
        const Value target = relative ? plus(s.r[i.m & 15], a + 4) : s.r[i.m & 15];

        if (walk_.tables.count(a) || walk_.handlers.count(a)) return;
        const TableContext c{map_, walk_, constants_, s};
        FoundTable known;
        if (!call && from_configuration(a, &known)) {            // wins. Where the table is, when the code says the same, is worth knowing: its bytes are data
            FoundTable same;
            const bool agrees = find_table(c, i, target, &same) && !same.open && says_the_same(same, known);
            if (agrees) { same.targets = known.targets; known = std::move(same); }       // in the order that the configuration has them
            take(a, std::move(known));
            return;
        }
        if (target.known()) {
            walk_.targets[a] = target.offset;
            walk_.unresolved.erase(a);
            const uint32_t to = map_.fold(target.offset);
            slot_literal(i, to);
            if (call) walk_.calls.insert(target.offset);
            else if (map_.inside(to)) walker_.reach(to, kJumped);
            else walk_.tails.insert(target.offset);
            return;
        }
        if (target.symbol != Constants::kLost && constants_.symbol(target.symbol).kind == Symbol::choice && (call || !relative)) {
            // Calls of one function or another; and jumps, when they lead out of the section.
            const std::vector<uint32_t> numbers = constants_.symbol(target.symbol).numbers;
            FoundTable t;
            if (!call && find_table(c, i, target, &t)) { take(a, std::move(t)); return; }
            for (uint32_t n : numbers) walk_.calls.insert(target.offset + target.scale * n);
            walk_.unresolved.insert(a);
            return;
        }
        FoundTable t;
        const bool found = find_table(c, i, target, &t);
        if (call) {
            if (found && !t.open) { walk_.unresolved.erase(a); walk_.handlers[a] = std::move(t); }
            else walk_.unresolved.insert(a);
            return;
        }
        // Another function that has the same code may have seen more: the comparison, or the table's address.
        const auto before = around_.tables ? around_.tables->find(a) : std::map<uint32_t, FoundTable>::const_iterator();
        if ((!found || t.open) && around_.tables && before != around_.tables->end()) t = before->second;
        else if (!found && i.op == Op::braf) t.open = true;                              // it stays in its function, wherever it goes
        else if (!found) { walk_.unresolved.insert(a); return; }
        take(a, std::move(t));
    }

    bool changed() const { return changed_; }                    // a table is new, or longer: what registers hold where it leads has to be looked at again

    // GCC has one `jmp @r0` for all switches of a function, and each of them comes there with a `bra`. What the register holds is only known on the way.
    void arrives(const State& s, const Instruction& i) override { arrivals_[i.address].push_back(s); }
    void finish() {
        for (const auto& [a, states] : arrivals_) {
            if (states.size() < 2 || walk_.targets.count(a)) continue;
            const bool given = around_.config && around_.config->jump_tables.count(a);
            const Instruction& i = map_.at(a);
            const auto have = walk_.tables.find(a);
            FoundTable all = given || have == walk_.tables.end() || have->second.open ? FoundTable{} : have->second;
            bool every = true;
            for (const State& s : states) {
                const Value target = i.op == Op::braf ? plus(s.r[i.m & 15], a + 4) : s.r[i.m & 15];
                FoundTable t;
                if (target.known() && map_.inside(map_.fold(target.offset))) {
                    t.targets.push_back(map_.fold(target.offset));
                    t.view = target.offset - t.targets[0];
                } else if (!find_table({map_, walk_, constants_, s}, i, target, &t) || t.open) {
                    every = false;
                    continue;
                }
                if (!all.targets.empty() && all.view != t.view) { every = false; continue; }
                add_table(all, t);
            }
            if (all.targets.empty()) continue;
            if (given) {                                         // only where the tables are
                if (every && have != walk_.tables.end() && says_the_same(all, have->second)) { all.targets = have->second.targets; have->second = std::move(all); }
                continue;
            }
            take(a, std::move(all));
            if (!every) walk_.unresolved.insert(a);
        }
    }

private:
    static bool says_the_same(const FoundTable& x, const FoundTable& y) {
        return x.view == y.view && std::set<uint32_t>(x.targets.begin(), x.targets.end()) == std::set<uint32_t>(y.targets.begin(), y.targets.end());
    }
    static void add_table(FoundTable& all, const FoundTable& t) {
        const bool first = all.targets.empty();
        for (uint32_t to : t.targets) if (std::find(all.targets.begin(), all.targets.end(), to) == all.targets.end()) all.targets.push_back(to);
        for (const ProgramRange& r : t.spans) {
            if (all.covers(r.address)) continue;                 // seen in the turn before
            all.spans.push_back(r);
            all.reads.insert(all.reads.end(), t.reads.begin(), t.reads.end());
        }
        all.view = t.view;
        all.table = first || all.table == t.table ? t.table : 0;
    }
    bool from_configuration(uint32_t a, FoundTable* out) const {
        if (!around_.config) return false;
        const auto at = around_.config->jump_tables.find(a);
        if (at == around_.config->jump_tables.end()) return false;
        for (uint32_t t : at->second) {
            const uint32_t to = map_.fold(t);
            out->view = t - to;
            if (map_.inside(to) && std::find(out->targets.begin(), out->targets.end(), to) == out->targets.end()) out->targets.push_back(to);
        }
        return true;
    }
    void take(uint32_t a, FoundTable t) {
        for (uint32_t target : t.targets) walker_.reach(target, kJumped);
        if (t.open) walk_.unresolved.insert(a); else walk_.unresolved.erase(a);
        const auto [at, fresh] = walk_.tables.try_emplace(a);
        changed_ |= fresh || at->second.targets.size() != t.targets.size();
        at->second = std::move(t);
    }
    // A literal in the slot of a jump through a register, on the SH-2: it lies where the destination says. The generated code computes the address, so it is not a constant.
    void slot_literal(const Instruction& i, uint32_t to) {
        const Instruction& slot = map_.at(i.address + 2);
        if (slot.op != Op::mov_w_pc && slot.op != Op::mov_l_pc) return;
        const uint32_t address = slot.target_from(to - 2);
        const uint8_t bytes = slot.op == Op::mov_l_pc ? 4 : 2;
        if (map_.holds(address, bytes)) { Literal& l = walk_.literals[address]; l.bytes = std::max(l.bytes, bytes); }
    }

    const SectionMap& map_;
    const Surroundings& around_;
    Walk& walk_;
    Walker& walker_;
    const Constants& constants_;
    std::map<uint32_t, std::vector<State>> arrivals_;
    bool changed_ = false;
};

// What the values say besides where jumps go.
class Learner final : public Constants::Observer {
public:
    Learner(const SectionMap& map, Learned& out) : map_(map), out_(out) {}

    void instruction(const State& s, const Instruction& i, const Instruction* branch) override {
        if (i.op == Op::pref) out_.inner = true;
        for (unsigned k = 0; k < 15; ++k) if (s.r[k].known() && map_.profile == Profile::sh4 && s.r[k].offset >> 26 == 0x38 && !(s.r[k].offset & 3)) out_.inner = true;
        if (const auto where = Constants::access(s, i)) access(s, i, *where);
        const Value m = s.r[i.m & 15], n = s.r[i.n & 15];
        switch (i.op) {
            case Op::mov_l_pc: if (const uint32_t at = i.target(); !branch && map_.holds(at, 4)) out_.pointers.insert(map_.word(at)); break;
            case Op::add: if (m.known() && n.known()) out_.computed.insert(m.offset + n.offset); break;
            case Op::lds_pr: case Op::ldc_spc: if (m.known()) out_.landings.insert(m.offset); break;
            case Op::lds_l_pr: case Op::ldc_l_spc: if (const Value* v = Constants::remembered(s, m, 4); v && v->known()) out_.landings.insert(v->offset); break;
            case Op::ldc_vbr: if (m.known()) out_.vbr.insert(m.offset); break;
            default: break;
        }
    }
    void leaves(uint32_t function, const State& s) override {
        Kept now;
        for (unsigned k = 0; k < 7; ++k) if (s.r[8 + k].known()) { now.known |= uint8_t(1u << k); now.value[k] = s.r[8 + k].offset; }
        const auto [at, fresh] = out_.exits.try_emplace(function, now);
        if (!fresh) meet_kept(at->second, now);
    }

private:
    // The store queues; the cache as memory (memory.hpp, `inner` of both consoles).
    bool inner(uint32_t a) const { return map_.profile == Profile::sh4 ? a >> 26 == 0x38 || a >> 26 == 0x1F : a >> 12 == 0xC0000; }

    void access(const State& s, const Instruction& i, const Constants::Access& where) {
        const Value& a = where.address;
        // A number that goes to memory may be a pointer that somebody calls later.
        switch (i.op) {
            case Op::mov_l_store: case Op::mov_l_store_dec: case Op::mov_l_store_disp: case Op::mov_l_store_r0: keep_pointer(s.r[i.m & 15]); break;
            case Op::mov_l_store_gbr: keep_pointer(s.r[0]); break;
            default: break;
        }
        if (a.symbol == Constants::kLost) return;
        if (inner(a.offset)) out_.inner = true;
        const uint32_t in_section = map_.fold(a.offset);
        if (map_.holds(in_section, 1)) out_.dereferenced.insert(in_section);              // with an index too: the base of a table
        if (!a.known()) return;
        if (where.store) out_.stores.push_back({a.offset, where.bytes});
        else out_.looks[i.address] = a.offset;
    }
    void keep_pointer(const Value& v) { if (v.known()) out_.pointers.insert(v.offset); }

    const SectionMap& map_;
    Learned& out_;
};

// Code inside of what somebody said is this function, that no jump is known to lead to: behind a jump that always leaves, or behind data.
bool sweep(const SectionMap& map, Walk& walk, Walker& walker) {
    const auto known = [&](uint32_t a) {
        if (walk.starts.count(a) || walk.slots.count(a) || walk.reached.count(a) || map.role(a)) return true;
        for (uint32_t before : {0u, 2u}) if (const auto l = walk.literals.find(a - before); l != walk.literals.end() && l->second.bytes > before) return true;
        for (const auto& [jump, t] : walk.tables) if (t.covers(a)) return true;
        return false;
    };
    bool behind = false;                                         // something that is known, and padding
    for (uint32_t a = walk.address; a - walk.address < walk.size && map.holds(a, 2); a += 2) {
        if (known(a)) { behind = true; continue; }
        if (!behind || map.half(a) == 0x0009 || map.half(a) == 0) continue;
        if (reads_like_code(map, a)) { walker.reach(a, kJumped); return true; }
        behind = false;
    }
    return false;
}

bool jumps_nobody_understands(const SectionMap& map, const Walk& walk) {
    return std::any_of(walk.unresolved.begin(), walk.unresolved.end(), [&](uint32_t a) { return !map.at(a).is(isa::kCall); });
}

}  // namespace

void meet_kept(Kept& into, const Kept& other) {
    for (unsigned k = 0; k < 7; ++k) if (!(other.known >> k & 1) || other.value[k] != into.value[k]) { into.known &= uint8_t(~(1u << k)); into.value[k] = 0; }
}

void follow_function(const SectionMap& map, const Surroundings& around, Walk& walk) {
    // Every turn decides at least one more thing (Walker::mend), so it ends by itself. The limit is for what nobody thought of.
    for (unsigned attempt = 0; attempt < 4096; ++attempt) {
        Walker walker(map, around.is_function, walk);
        walker.begin_again();
        walker.reach(walk.address, kEntered);
        walker.follow();
        Constants constants(map, walk);
        bool again = false;
        for (;;) {
            again = walker.mend();                               // before anything is concluded from it
            if (again) break;
            constants.run();
            walk.targets.clear();
            Resolver resolver(map, around, walk, walker, constants);
            constants.observe(resolver);
            resolver.finish();
            if (walker.follow() || resolver.changed()) continue;
            if (!walk.size || !jumps_nobody_understands(map, walk) || !sweep(map, walk, walker)) break;
            walker.follow();
        }
        if (again) continue;
        Learner learner(map, walk.learned);
        constants.observe(learner);
        return;
    }
    walk.bad.push_back({walk.address, "code that contradicts itself"});
}

}  // namespace nue::legacy::sh::recomp::discovery
