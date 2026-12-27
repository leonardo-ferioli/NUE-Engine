#include "analyse/modes_follow.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::modes {

using discovery::always_leaves;
using discovery::length;

bool meet(Summary* into, const Summary& other, std::vector<uint32_t>* lost) {
    if (!other.returns) return false;
    if (!into->returns) { *into = other; return true; }
    bool changed = false;
    for (unsigned k = 0; k < kGiven; ++k) changed |= meet(&into->out[k], other.out[k], lost);
    return changed;
}

bool Shape::start(uint32_t a) const { return std::binary_search(starts.begin(), starts.end(), a); }

// ---------------------------------------------------------------------------------------------------- all functions
static void sort_once(std::vector<uint32_t>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

static Shape shape_of(const Whole& whole, uint32_t index) {
    const GuestFunction& f = whole.analysis.functions[index];
    const SectionMap& map = *whole.maps[f.section];
    Shape s;
    for (const Block& b : f.blocks) for (uint32_t a = b.address; a < b.end; a += length(map.at(a))) s.starts.push_back(a);
    sort_once(s.starts);

    std::vector<uint32_t> explained = {f.address};               // addresses that something in the function leads to
    bool open = false;
    const auto to = [&](uint32_t address) {
        const uint32_t here = map.fold(address);
        if (s.start(here)) { s.meets.push_back(here); explained.push_back(here); return; }
        if (const uint32_t callee = whole.function_at(index, address); callee != kAnyone) s.callees.push_back(callee);
    };
    s.meets.push_back(f.address);
    for (const Block& b : f.blocks) {
        s.meets.push_back(b.address);
        uint32_t last = b.address;
        while (last + length(map.at(last)) < b.end) last += length(map.at(last));
        if (!always_leaves(map.at(last))) to(b.end);
    }
    for (uint32_t a : s.starts) {
        const Instruction& i = map.at(a);
        const bool stops = i.op == Op::trapa || i.op == Op::sleep || i.op == Op::pref || i.op == Op::ldc_sr || i.op == Op::ldc_l_sr;
        if (stops || i.is(isa::kCall) || i.is(isa::kConditional)) explained.push_back(a + length(i));
        if (!i.is(isa::kBranch) || i.is(isa::kReturn)) continue;
        const auto known = f.targets.find(a);
        if (i.is(isa::kCall)) {
            const uint32_t callee = !i.is(isa::kIndirect) ? whole.function_at(index, i.target()) : known != f.targets.end() ? whole.function_at(index, known->second) : kAnyone;
            if (callee != kAnyone) s.callees.push_back(callee);
        } else if (!i.is(isa::kIndirect)) to(i.target());
        else if (known != f.targets.end()) to(known->second);
    }
    for (const JumpTable& t : f.tables) {
        open |= t.open;
        for (const std::vector<uint32_t>* part : {&t.targets, &t.outside}) for (uint32_t target : *part) to(target);
    }
    sort_once(s.callees);
    sort_once(explained);
    if (!open) for (uint32_t l : f.labels) if (s.start(l) && !std::binary_search(explained.begin(), explained.end(), l)) { s.strange.push_back(l); s.meets.push_back(l); }
    std::erase_if(s.meets, [&](uint32_t a) { return !s.start(a); });
    sort_once(s.meets);
    return s;
}

Whole::Whole(const Program& p, const Config& c, const Analysis& a) : program(p), config(c), analysis(a) {
    for (uint32_t s = 0; s < program.sections.size(); ++s) maps.push_back(std::make_unique<SectionMap>(program, s, nullptr));
    const uint32_t count = uint32_t(analysis.functions.size());
    shapes.reserve(count);
    for (uint32_t f = 0; f < count; ++f) shapes.push_back(shape_of(*this, f));
    summaries.resize(count);
    taken.resize(count);
    anyone.returns = true;
    anyone.out[kFpscr] = given(kFpscr);
}

uint32_t Whole::function_at(uint32_t from, uint32_t address) const {
    const GuestFunction* f = analysis.resolve(program, from, address);
    return f ? uint32_t(f - analysis.functions.data()) : kAnyone;
}

void Whole::take(uint32_t address) {
    if (address & 1) return;
    for (uint32_t s = 0; s < program.sections.size(); ++s) {
        const auto found = analysis.by_address.find(code_address(program, s, address));
        if (found == analysis.by_address.end()) continue;
        for (size_t f : found->second) if (analysis.functions[f].section == s && !taken[f]) { taken[f] = 1; newly_taken.push_back(uint32_t(f)); }
    }
}

static bool touches(const std::vector<ProgramRange>& ranges, uint32_t address, uint32_t bytes) {
    for (const ProgramRange& r : ranges) if (address - r.address < r.size || r.address - address < bytes) return true;
    return false;
}

// The same rule as the emitter's (Unit::literal): what it reads when the code runs is not a constant here either.
bool Whole::literal(uint32_t section, const Instruction& i, uint32_t* value) const {
    const uint32_t address = i.target(), bytes = i.op == Op::mov_l_pc ? 4 : 2;
    const ProgramSection& s = program.sections[section];
    const SectionConfig* c = config.section(s.name);
    if (analysis.changing_literals.count({section, address}) || touches(s.ignored, address, bytes)) return false;
    if (c && (c->literals_change || c->changing_literals.count(address) || touches(c->ignored, address, bytes))) return false;
    if (bytes == 4) return program.read_word(section, address, value);
    uint16_t half = 0;
    if (!program.read_half(section, address, &half)) return false;
    *value = uint32_t(int32_t(int16_t(half)));
    return true;
}

// ---------------------------------------------------------------------------------------------------- one function
Follower::Follower(Whole& whole, uint32_t function)
    : whole_(whole), index_(function), function_(whole.analysis.functions[function]), map_(*whole.maps[function_.section]), shape_(whole.shapes[function]), at_(shape_.meets.size()), reached_(shape_.meets.size()) {}

const JumpTable* Follower::table_of(uint32_t jump) const {
    for (const JumpTable& t : function_.tables) if (t.jump == jump) return &t;
    return nullptr;
}

void Follower::escape_lost() {
    for (uint32_t v : lost_) whole_.take(v);
    lost_.clear();
}

void Follower::come(uint32_t a, const State& s) {
    if (calls_ || uses_) return;                                 // everything is known already
    const auto at = std::lower_bound(shape_.meets.begin(), shape_.meets.end(), a);
    if (at == shape_.meets.end() || *at != a) return;
    const uint32_t n = uint32_t(at - shape_.meets.begin());
    if (!reached_[n]) { reached_[n] = 1; at_[n] = s; waiting_.insert(n); return; }
    if (meet(&at_[n], s, &lost_)) waiting_.insert(n);
    escape_lost();
}

void Follower::drain() {
    while (!waiting_.empty()) {
        const uint32_t n = *waiting_.begin();
        waiting_.erase(waiting_.begin());
        line(shape_.meets[n], at_[n]);
    }
}

void Follower::run() {
    come(function_.address, entered());
    for (uint32_t a : shape_.strange) come(a, stranger());
    drain();
    if (!whole_.late) return;
    for (size_t n = 0; n < shape_.meets.size(); ++n) if (!reached_[n]) { come(shape_.meets[n], stranger()); drain(); }
}

void Follower::record(std::vector<Call>* calls, std::vector<Use>* uses) {
    calls_ = calls;
    uses_ = uses;
    for (size_t n = 0; n < shape_.meets.size(); ++n) if (reached_[n]) line(shape_.meets[n], at_[n]);
    calls_ = nullptr;
    uses_ = nullptr;
}

void Follower::use(const Instruction& i, const State& s) {
    if (uses_ && i.is(isa::kByPr | isa::kBySz)) uses_->push_back({i.address, s.r[kFpscr].at(kPrBit), s.r[kFpscr].at(kSzBit)});
}

void Follower::go(uint32_t to, const State& s) {
    const uint32_t here = map_.fold(to);
    if (shape_.start(here)) come(here, s);
    else tail(to, s);
}

// Goes on in another function, which returns to whoever called this one.
void Follower::tail(uint32_t address, State s) {
    if (function_.nowhere.count(address) || function_.nowhere.count(map_.fold(address))) return;
    const Word back = s.r[kPr];
    if (call(whole_.function_at(index_, address), address, s)) leave(std::move(s), back);
}

// A function that goes back to where it was called from has done to FPSCR what it has done. One that goes anywhere else (a task switch, longjmp) says nothing about what is there when somebody comes to that place.
void Follower::leave(State s, const Word& to) {
    if (!to.untouched(kPr)) { escape(to); s.r[kFpscr] = {}; }
    escape(s.r[0]);
    escape(s.r[1]);
    Summary now;
    now.returns = true;
    now.out = s.r;
    meet(&summary_, now, &lost_);
    escape_lost();
}

bool Follower::call(uint32_t callee, uint32_t address, State& s) {
    for (unsigned k = 0; k < 8; ++k) if (s.r[k].kind != Word::number || s.r[k].value != address) escape(s.r[k]);          // arguments
    if (calls_) {
        Call c;
        c.callee = callee;
        for (unsigned k = 0; k < kGiven; ++k) for (unsigned which : {kPrBit, kSzBit}) c.with[k][which] = s.r[k].at(which);
        calls_->push_back(c);
    }
    static const Summary nobody_knows = [] { Summary n; n.returns = true; return n; }();
    const Summary* does = &whole_.anyone;
    if (callee == kAnyone) {
        asks_anyone_ = true;
        if (address) whole_.take(address);                       // several programs have a function there
    } else {
        called_.insert(callee);
        does = &whole_.summaries[callee];
        if (!does->returns) {
            if (!whole_.late) return false;
            does = &nobody_knows;
        }
    }
    const State before = s;
    for (uint8_t k = 0; k < kGiven; ++k) {
        s.r[k] = substitute(does->out[k], before);
        // r8 to r15 belong to the caller: the convention of both compilers. A function that is seen to change them has its way; of one that cannot be followed to its end it is taken for granted.
        if (k >= 8 && k <= 15 && does->out[k].kind == Word::unknown) s.r[k] = before.r[k];
    }
    s.forget_below(before.r[15]);
    return true;
}

void Follower::indirect(const Instruction& i, const Word& target, const State& s) {
    if (const JumpTable* t = table_of(i.address); t && !(t->targets.empty() && t->outside.empty())) {
        for (uint32_t to : t->targets) go(to, s);
        for (uint32_t to : t->outside) tail(to, s);
        return;
    }
    const auto known = function_.targets.find(i.address);
    if (known != function_.targets.end()) go(known->second, s);
    else if (i.op == Op::jmp && target.untouched(kPr)) leave(s, target);                 // sts pr,r1 ... jmp @r1
    else if (target.kind == Word::number) go(target.value, s);
    else {
        State there = s;
        if (call(kAnyone, 0, there)) leave(std::move(there), s.r[kPr]);
    }
}

void Follower::line(uint32_t a, State s) {
    for (bool first = true;; first = false) {
        if (!first && std::binary_search(shape_.meets.begin(), shape_.meets.end(), a)) { come(a, s); return; }
        if (!shape_.start(a)) { tail(a, std::move(s)); return; }
        const Instruction& i = map_.at(a);
        use(i, s);
        if (!i.is(isa::kBranch)) { step(s, i); a += 2; continue; }

        // The order of a delayed jump: what it reads, PR, the slot, the jump.
        Word target = i.is(isa::kIndirect) ? s.r[i.m & 15] : number(i.target());
        if (i.op == Op::braf || i.op == Op::bsrf) target = add(target, number(a + 4));
        const Word back = s.r[kPr];
        const uint32_t next = a + length(i);
        if (i.is(isa::kCall)) s.r[kPr] = number(next);
        if (i.is(isa::kDelayed)) {
            const Instruction& slot = map_.at(a + 2);
            use(slot, s);
            step(s, slot);
        }
        if (i.is(isa::kConditional)) { go(i.target(), s); a = next; continue; }
        if (i.is(isa::kReturn)) { leave(std::move(s), i.op == Op::rte ? Word{} : back); return; }
        if (!i.is(isa::kCall)) {
            if (i.is(isa::kIndirect)) indirect(i, target, s);
            else go(i.target(), s);
            return;
        }
        const auto known = function_.targets.find(a);
        const uint32_t address = i.is(isa::kIndirect) && known != function_.targets.end() ? known->second : target.kind == Word::number ? target.value : 0;
        if (!call(address ? whole_.function_at(index_, address) : kAnyone, address, s)) return;
        a = next;
    }
}

}  // namespace nue::legacy::sh::recomp::modes
