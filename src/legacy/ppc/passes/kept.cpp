#include "passes/kept.hpp"
#include "passes/frame_state.hpp"
#include "passes/operands.hpp"

#include <unordered_map>

namespace nue::legacy::ppc::tool::passes {
namespace {
using Is = Value::Is;
using What = Memory::What;

bool always(const Insn& i) { return (i.rd() & 0x14) == 0x14; }          // BO

class Finder {
public:
    Finder(const Unit& unit, const Regs& wanted) : unit_(unit), wanted_(wanted) {}
    std::map<uint32_t, Kept> run();

    const std::vector<Insn>& helper(uint32_t address) {
        const auto known = helpers_.find(address);
        return known != helpers_.end() ? known->second : helpers_.emplace(address, save_helper(unit_, address)).first->second;
    }
    // The function that a branch to this address enters. Null: none, and the code stops there.
    const Function* function(uint32_t address) const {
        if (const Function* f = unit_.function_at(address)) return f;
        const Function* f = unit_.function_around(address);
        return f && f->flat && f->entries.contains(address) ? f : nullptr;
    }
    const Kept& facts(const Function& f) const { return found_.at(f.address); }

private:
    Kept flat(const Function& f) const;
    template <class F> void each_target(const Function& f, F g) const;
    const Unit& unit_;
    const Regs wanted_;
    std::map<uint32_t, Kept> found_;
    std::unordered_map<uint32_t, std::vector<Insn>> helpers_;
};

// One function, followed from its start along every way.
class Walk {
public:
    Walk(Finder& finder, const Unit& unit, const Function& function, const Regs& wanted) : finder_(finder), u_(unit), f_(function), wanted_(wanted) {}
    Kept run();

private:
    struct Act { std::pair<uint32_t, uint32_t> place; Regs registers; };
    struct Piece { int32_t at; uint32_t bytes; Regs registers; };       // of the frame

    void find_places();
    void follow(uint32_t at, State s);
    void go(uint32_t to, const State& s);
    void jump(uint32_t to, const State& s, bool plain);
    void call(State& s, uint32_t to, bool plain);
    void scratch_is_gone(State& s) const { for (const uint32_t n : {0u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u}) s.r[n] = {}; }
    void run_helper(State& s, const std::vector<Insn>& code);
    void leave(const State& s) { k_.changes |= wanted_ - s.intact; }
    bool frame_begins(uint32_t at) const;

    void step(State& s, const Insn& i);
    void several(State& s, const Insn& i);
    void access(State& s, const Insn& i, const Memory& m);
    void store(State& s, const Insn& i, const Memory& m, const Value& at, const Regs& whole);
    void load(State& s, const Insn& i, const Memory& m, const Value& at, const Regs& whole);

    // Reading a register: when it may hold the caller's number, or the caller's CR, the function wants it.
    void use(const State& s, const Regs& r, bool conditions_too = true) {
        k_.reads |= r & s.perhaps;
        if (conditions_too && (s.conditions & uint32_t(r.lo)) != 0) k_.reads |= wanted_ & condition_fields(0xFF);
    }
    void set(State& s, uint32_t n, const Value& v) const {
        s.r[n] = v;
        s.intact = s.intact - one(kGpr + n);
        s.perhaps = s.perhaps - one(kGpr + n);
        s.conditions = v.is == Is::Conditions ? s.conditions | 1u << n : s.conditions & ~(1u << n);
    }
    void written(State& s, const Touch& t) const {
        s.intact = s.intact - t.written;
        s.perhaps = s.perhaps - t.whole;
        each(t.written & range(kGpr, kGpr + 31), [&](uint32_t n) { s.r[n] = {}; s.conditions &= ~(1u << n); });
    }
    void act(const Insn& i, const Regs& r) { if (recording_ && r.any()) acts_.push_back({{site_, i.address}, r}); }
    void finish();

    Finder& finder_;
    const Unit& u_;
    const Function& f_;
    const Regs wanted_;
    Kept k_;
    std::set<uint32_t> places_;         // that something inside jumps to
    std::map<uint32_t, State> states_;  // what is known at the start and at each of the places
    std::vector<uint32_t> work_;
    bool recording_ = false;            // the states are what they will be: now the instructions are written down
    uint32_t site_ = 0;
    std::vector<Act> acts_;
    std::vector<Piece> saved_, loaded_;
    Regs stored_, restored_;
};

void Walk::find_places() {
    const auto add = [&](uint32_t to) { if (to - f_.address < f_.size && !u_.external(to)) places_.insert(to); };
    for (uint32_t at = f_.address; at < f_.address + f_.size; at += 4) {
        const Insn i = u_.insn(at);
        if ((i.op == Op::b || i.op == Op::bc) && !i.link() && !u_.linked.contains(at)) add(u_.branch_target(i));
        if (const auto t = u_.jump_tables.find(at); t != u_.jump_tables.end()) for (const uint32_t to : t->second.labels) add(to);
    }
}
void Walk::go(uint32_t to, const State& s) {
    if (recording_) return;
    const auto [at, fresh] = states_.try_emplace(to, s);
    if (fresh || at->second.join(s)) work_.push_back(to);
}

void Walk::run_helper(State& s, const std::vector<Insn>& code) {
    if (recording_) k_.helpers[site_] = code;
    for (const Insn& i : code) step(s, i);
}
void Walk::jump(uint32_t to, const State& s, bool plain) {
    if (u_.external(to)) return leave(s);                               // what is not translated here follows the convention
    if (to - f_.address < f_.size) return go(to, s);
    const Function* g = finder_.function(to);
    if (!g) return;                                                     // PPC_STOP
    if (plain)
        if (const std::vector<Insn>& code = finder_.helper(to); !code.empty()) {
            State end = s;
            run_helper(end, code);
            return leave(end);
        }
    k_.reads |= finder_.facts(*g).reads & s.perhaps;
    k_.changes |= finder_.facts(*g).changes;
    leave(s);
}
void Walk::call(State& s, uint32_t to, bool plain) {
    if (!u_.external(to))
        if (const Function* g = finder_.function(to)) {
            if (plain) if (const std::vector<Insn>& code = finder_.helper(to); !code.empty()) return run_helper(s, code);
            const Kept& k = finder_.facts(*g);
            k_.reads |= k.reads & s.perhaps;
            s.intact = s.intact - k.changes;
            each(k.changes & range(kGpr, kGpr + 31), [&](uint32_t n) { s.r[n] = {}; });
        }
    scratch_is_gone(s);
}
bool Walk::frame_begins(uint32_t at) const {
    for (uint32_t k = 0; k < 2; ++k) {
        const Insn i = u_.insn(at + 4 * k);
        if ((i.op == Op::stwu || i.op == Op::stdu) && i.rd() == 1 && i.ra() == 1) return true;
        if (i.op == Op::mfspr && i.spr() == 8) return true;
    }
    return false;
}

void Walk::follow(uint32_t start, State s) {
    bool called = false;                                                // by the instruction before
    for (uint32_t at = start;; at += 4) {
        if (at - f_.address >= f_.size) {
            // The compilers write nothing after a call that does not come back. What follows is another function, which begins while this one's frame is still there.
            if (called && !(s.r[1] == Value{Is::Frame, 0}) && frame_begins(at)) return;
            return jump(at, s, false);
        }
        if (at != start && places_.contains(at)) return go(at, s);
        const Insn i = u_.insn(at);
        site_ = at;
        called = false;
        const bool linked = u_.linked.contains(at);
        switch (i.op) {
            case Op::invalid: return;
            case Op::rfi: case Op::rfid: return leave(s);
            case Op::b:
                if (!i.link()) return linked ? leave(s) : jump(u_.branch_target(i), s, true);
                if (linked) scratch_is_gone(s);
                else if (const uint32_t to = u_.branch_target(i); to != at + 4) call(s, to, true);
                called = true;
                break;
            case Op::bc: {
                use(s, touch(i, *u_.cpu).read);
                const uint32_t to = linked ? 0 : u_.branch_target(i);
                if (!i.link()) {
                    if (linked) leave(s);
                    else jump(to, s, false);
                    if (always(i)) return;
                } else if (to != at + 4) {
                    State taken = s;
                    if (linked) scratch_is_gone(taken);
                    else call(taken, to, false);
                    if (always(i)) s = std::move(taken);
                    else s.join(taken);
                }
                break;
            }
            case Op::bclr: case Op::bcctr: {
                use(s, touch(i, *u_.cpu).read);
                if (i.link()) { scratch_is_gone(s); called = always(i); break; }
                const auto table = u_.jump_tables.find(at);
                if (i.op == Op::bcctr && table != u_.jump_tables.end()) for (const uint32_t to : table->second.labels) jump(to, s, false);
                else leave(s);
                if (always(i)) return;
                break;
            }
            default: step(s, i); break;
        }
    }
}

void Walk::step(State& s, const Insn& i) {
    const uint32_t d = i.rd(), a = i.ra(), b = i.rb();
    const auto copy = [&](uint32_t to, uint32_t from) {
        use(s, one(kGpr + from), false);
        const Value v = s.r[from];
        const bool conditions = (s.conditions >> from & 1) != 0;
        set(s, to, v);
        if (conditions) s.conditions |= 1u << to;
    };
    Memory m;
    if (memory(i, *u_.cpu, m)) return access(s, i, m);
    switch (i.op) {
        case Op::addi: case Op::addis: {
            const bool known = !u_.linked.contains(i.address) && !u_.immediates.contains(i.address);
            const int32_t n = i.op == Op::addi ? i.simm() : int32_t(i.uimm() << 16);
            if (a != 0) use(s, one(kGpr + a));
            return set(s, d, !known ? Value{} : a == 0 ? Value{Is::Number, n} : plus(s.r[a], n));
        }
        case Op::add:
            use(s, one(kGpr + a) | one(kGpr + b));
            return set(s, d, plus(s.r[a], s.r[b]));
        case Op::or_:
            if (d != b) break;
            if (a != d) copy(a, d);                                     // mr
            return;
        case Op::ori:
            if (i.uimm() == 0) { if (a != d) copy(a, d); return; }
            use(s, one(kGpr + d));
            return set(s, a, s.r[d].is == Is::Number ? Value{Is::Number, int32_t(uint32_t(s.r[d].n) | i.uimm())} : Value{});
        case Op::mfcr: case Op::mfocrf: {
            const uint32_t mask = i.op == Op::mfcr ? 0xFFu : i.bits(12, 20);
            const Regs fields = condition_fields(mask) & wanted_;
            const bool save = fields.any() && s.intact.holds(fields);
            if (save) act(i, fields);
            else use(s, fields);
            return set(s, d, save ? Value{Is::Conditions, int32_t(mask)} : Value{});
        }
        case Op::mtcrf: case Op::mtocrf: {
            const Regs fields = condition_fields(i.bits(12, 20)) & wanted_;
            const Value v = s.r[d];
            if (fields.any() && v.is == Is::Conditions && condition_fields(uint32_t(v.n)).holds(fields)) {
                s.intact |= fields;
                s.perhaps |= fields;
                return act(i, fields);
            }
            use(s, one(kGpr + d));
            s.intact = s.intact - fields;
            s.perhaps = s.perhaps - fields;
            return;
        }
        case Op::lmw: case Op::stmw: return several(s, i);
        default: break;
    }
    const Touch t = touch(i, *u_.cpu);
    use(s, t.read);
    written(s, t);
}

// lmw and stmw: from rD to r31, one word each.
void Walk::several(State& s, const Insn& i) {
    const Regs all = range(kGpr + i.rd(), kGpr + 31);
    if (i.ra() != 0) use(s, one(kGpr + i.ra()));
    const Value at = plus(i.ra() == 0 ? Value{Is::Number, 0} : s.r[i.ra()], i.simm());
    const uint32_t bytes = 4 * (32 - i.rd());
    const bool ours = !u_.cpu->mode64 && at.frame() && wanted_.holds(all);
    if (i.op == Op::stmw) {
        const bool save = ours && s.intact.holds(all);
        if (at.frame()) s.forget(at.n, bytes);
        if (!save) return use(s, all);
        for (uint32_t n = i.rd(); n < 32; ++n) s.put({at.n + int32_t(4 * (n - i.rd())), 4, one(kGpr + n), {}});
        act(i, all);
        if (recording_) { saved_.push_back({at.n, bytes, all}); stored_ |= all; }
        return;
    }
    bool restore = ours;
    for (uint32_t n = i.rd(); n < 32 && restore; ++n) {
        const Slot* slot = s.find(at.n + int32_t(4 * (n - i.rd())), 4);
        restore = slot && slot->holds == one(kGpr + n);
    }
    written(s, {{}, all, all});
    if (restore) {
        s.intact |= all;
        s.perhaps |= all;
        act(i, all);
        if (recording_) restored_ |= all;
    } else if (recording_ && at.frame()) loaded_.push_back({at.n, bytes, {}});
}

void Walk::access(State& s, const Insn& i, const Memory& m) {
    const uint32_t d = i.rd(), a = i.ra();
    const bool zero = a == 0 && !m.update;
    if (!zero) use(s, one(kGpr + a));
    if (m.indexed) use(s, one(kGpr + i.rb()));
    Value at = zero ? Value{Is::Number, 0} : s.r[a];
    at = m.indexed ? plus(at, s.r[i.rb()]) : plus(at, m.offset);
    Regs whole;
    switch (m.what) {
        case What::Gpr: whole = one(kGpr + d); break;
        case What::Fpr: whole = one(kFpr + d); break;
        case What::Pair: whole = one(kFpr + d) | one(kHalf + d); break;
        case What::Vector: whole = one(kVr + d); at.n &= ~15; break;    // r1 is a multiple of 16
        case What::Other: break;
    }
    m.store ? store(s, i, m, at, whole) : load(s, i, m, at, whole);
}

void Walk::store(State& s, const Insn& i, const Memory& m, const Value& at, const Regs& whole) {
    const uint32_t d = i.rd();
    if (i.op == Op::dcbz || i.op == Op::dcbzl || i.op == Op::dcbz_l) { if (at.frame()) s.forget(at.n - int32_t(m.bytes) + 1, 2 * m.bytes); return; }      // the block around it
    const bool word = m.what == What::Gpr || i.op == Op::stw || i.op == Op::stwx;                          // CR is saved as a word on the Cell too
    const Value v = m.what == What::Gpr || (word && s.r[d].is == Is::Conditions) ? s.r[d] : Value{};
    if (whole.any() && wanted_.holds(whole) && s.intact.holds(whole) && at.frame() && !m.update) {
        s.put({at.n, m.bytes, m.what == What::Pair ? one(kHalf + d) : whole, {}});
        act(i, whole);
        if (recording_) { saved_.push_back({at.n, m.bytes, whole}); stored_ |= whole; }
    } else {
        const bool conditions = v.is == Is::Conditions && at.frame() && !m.update;
        if (conditions) {
            const Regs fields = condition_fields(uint32_t(v.n)) & wanted_;
            act(i, fields);
            if (recording_) saved_.push_back({at.n, m.bytes, fields});
        }
        use(s, word ? one(kGpr + d) : touch(i, *u_.cpu).read, !conditions);
        if (at.frame()) {
            s.forget(at.n, m.bytes);
            if (v.is != Is::Unknown) s.put({at.n, m.bytes, {}, v});
        }
    }
    if (!m.update) return;
    if (i.ra() == 1) s.chain = v;
    set(s, i.ra(), at);
}

void Walk::load(State& s, const Insn& i, const Memory& m, const Value& at, const Regs& whole) {
    const uint32_t d = i.rd();
    const Slot* const slot = at.frame() ? s.find(at.n, m.bytes) : nullptr;
    const Regs there = m.what == What::Pair ? one(kHalf + d) : whole;   // the first half comes back as a single; the compilers load it once more, as a double
    if (slot && whole.any() && wanted_.holds(whole) && slot->holds == there && !m.update) {
        written(s, {{}, whole, {}});
        s.intact |= there;
        s.perhaps |= whole;
        act(i, whole);
        if (recording_) restored_ |= whole;
        return;
    }
    const bool general = m.what == What::Gpr || i.op == Op::lwz || i.op == Op::lwzx;
    Value v;
    if (slot && !slot->holds.any() && (m.what == What::Gpr || (general && slot->value.is == Is::Conditions))) v = slot->value;
    else if (m.what == What::Gpr && i.ra() == 1 && !m.indexed && m.offset == 0 && s.r[1].is == Is::Unknown) v = s.chain;
    if (recording_ && at.frame() && v.is == Is::Unknown) loaded_.push_back({at.n, m.bytes, {}});
    if (v.is == Is::Conditions) act(i, condition_fields(uint32_t(v.n)) & wanted_);
    written(s, touch(i, *u_.cpu));
    if (general) set(s, d, v);
    if (m.update) set(s, i.ra(), at);
}

void Walk::finish() {
    // What a save put into the frame and something else than its restore takes out again was no save.
    for (const Piece& l : loaded_) for (const Piece& s : saved_) if (Slot{l.at, l.bytes, {}, {}}.overlaps(s.at, s.bytes)) k_.reads |= s.registers;
    k_.reads |= stored_ - restored_;
    k_.given_back = wanted_ - k_.reads - k_.changes;
    // An instruction for several registers goes when none of them needs it, and stays with all of them otherwise.
    Regs idle = k_.given_back;
    for (bool again = true; again;) {
        again = false;
        for (const Act& a : acts_) if ((a.registers & idle).any() && !idle.holds(a.registers)) { idle = idle - a.registers; again = true; }
    }
    for (const Act& a : acts_) {
        k_.saved |= a.registers;
        if (idle.holds(a.registers)) { k_.idle.insert(a.place); k_.idle_registers |= a.registers; }
    }
}

Kept Walk::run() {
    find_places();
    State first;
    first.r[1] = {Is::Frame, 0};
    first.intact = first.perhaps = wanted_;
    states_.emplace(f_.address, first);
    work_.push_back(f_.address);
    while (!work_.empty()) {
        const uint32_t at = work_.back();
        work_.pop_back();
        follow(at, states_.at(at));
    }
    recording_ = true;
    for (const auto& [at, s] : states_) follow(at, s);
    finish();
    return std::move(k_);
}

template <class F> void Finder::each_target(const Function& f, F g) const {
    const auto add = [&](uint32_t to) { if (!unit_.external(to)) if (const Function* t = function(to)) g(*t); };
    for (uint32_t at = f.address; at < f.address + f.size; at += 4) {
        const Insn i = unit_.insn(at);
        if ((i.op == Op::b || i.op == Op::bc) && !unit_.linked.contains(at)) add(unit_.branch_target(i));
        if (const auto t = unit_.jump_tables.find(at); t != unit_.jump_tables.end()) for (const uint32_t to : t->second.labels) add(to);
    }
    add(f.address + f.size);
}

// Its jumps through LR and CTR may lead to any place in it, so nothing is followed: whatever it names it reads and changes.
Kept Finder::flat(const Function& f) const {
    Kept k;
    for (uint32_t at = f.address; at < f.address + f.size; at += 4) {
        const Touch t = touch(unit_.insn(at), *unit_.cpu);
        k.reads |= (t.read | t.written) & wanted_;
    }
    k.changes = k.reads;
    each_target(f, [&](const Function& g) { k.reads |= facts(g).reads; k.changes |= facts(g).changes; });
    return k;
}

std::map<uint32_t, Kept> Finder::run() {
    std::unordered_map<uint32_t, std::vector<uint32_t>> callers;
    std::vector<uint32_t> work;
    std::set<uint32_t> waiting;
    for (const auto& [address, f] : unit_.functions) {
        found_.emplace(address, Kept{});
        waiting.insert(address);
        work.push_back(address);
        each_target(f, [&, from = address](const Function& g) { if (std::vector<uint32_t>& c = callers[g.address]; c.empty() || c.back() != from) c.push_back(from); });
    }
    // Reads and changes only grow, so this ends. Most functions are looked at once.
    while (!work.empty()) {
        const uint32_t address = work.back();
        work.pop_back();
        waiting.erase(address);
        const Function& f = unit_.functions.at(address);
        Kept k = f.flat ? flat(f) : Walk(*this, unit_, f, wanted_).run();
        Kept& known = found_.at(address);
        const bool more = !known.reads.holds(k.reads) || !known.changes.holds(k.changes);
        known = std::move(k);
        if (more) for (const uint32_t c : callers[address]) if (waiting.insert(c).second) work.push_back(c);
    }
    return std::move(found_);
}
}  // namespace

std::map<uint32_t, Kept> find_kept(const Unit& unit, const Regs& wanted) { return Finder(unit, wanted).run(); }

std::vector<Insn> save_helper(const Unit& u, uint32_t address) {
    const Function* f = u.function_at(address);
    if (!f || f->flat || u.returning_twice.contains(address) || u.options.restore_context.contains(address)) return {};
    const Regs theirs = abi(*u.cpu).kept;
    const auto free = [](uint32_t n) { return n == 0 || n == 1 || n == 11 || n == 12; };
    std::vector<Insn> code;
    bool saves = false;
    for (uint32_t at = address; code.size() < 64; at += 4) {
        const Insn i = u.insn(at);
        if (i.op == Op::bclr && always(i) && !i.link() && saves) return code;
        Memory m;
        if (i.op == Op::lmw || i.op == Op::stmw) {
            if (i.rd() < 14) return {};
            saves = true;
        } else if (memory(i, *u.cpu, m)) {
            const uint32_t d = i.rd();
            if (m.update) return {};
            if ((m.what == What::Gpr && theirs.has(kGpr + d)) || ((m.what == What::Fpr || m.what == What::Pair) && theirs.has(kFpr + d)) || (m.what == What::Vector && theirs.has(kVr + d))) saves = true;
            else if (m.what != What::Gpr || !free(d)) return {};
        } else switch (i.op) {
            case Op::mfspr: case Op::mtspr: if (i.spr() != 8 || !free(i.rd())) return {}; break;           // LR
            case Op::addi: case Op::addis: if (!free(i.rd())) return {}; break;
            case Op::ori: case Op::or_: if (!free(i.ra())) return {}; break;
            default: return {};
        }
        code.push_back(i);
    }
    return {};
}

bool private_frame(const Unit& unit, const Function& f) {
    for (uint32_t at = f.address; at < f.address + f.size; at += 4) {
        const Insn i = unit.insn(at);
        const Touch t = touch(i, *unit.cpu);
        if (!(t.read | t.written).has(kGpr + 1)) continue;
        if (i.op == Op::addi && i.rd() == 1 && i.ra() == 1) continue;
        if ((i.op == Op::lmw || i.op == Op::stmw) && i.ra() == 1 && i.rd() > 1) continue;
        Memory m;
        if (!memory(i, *unit.cpu, m) || m.indexed || i.ra() != 1) return false;
        const bool own = info(info(i.op).operands[0]).kind == Kind::Gpr && i.rd() == 1;                    // r1 itself is stored, or loaded
        if (own && m.store && !(m.update && m.what == What::Gpr)) return false;
    }
    return true;
}

}  // namespace nue::legacy::ppc::tool::passes
