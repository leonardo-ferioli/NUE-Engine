#include "a32/analyse/walk.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
constexpr uint32_t kPatience = 64;              // joins of one block before nothing is assumed there any more
bool is_filler(const Instr& i) {                // what stands between a call and the data behind it: mov r8, r8; mov r0, r0; a halfword of zeros
    return i.op == Op::Nop || (i.op == Op::Mov && i.rd == i.rm && i.rs < 0 && i.amount == 0) || (i.thumb && i.raw == 0);
}
}  // namespace

bool Known::is_data(uint32_t address, uint32_t bytes) const {
    auto it = data.upper_bound(address);
    if (it != data.end() && it->first < address + bytes) return true;
    return it != data.begin() && std::prev(it)->second > address;
}
uint32_t Known::sized_owner(uint32_t key) const {
    auto it = sizes.upper_bound(key);
    for (int n = 0; n < 4 && it != sizes.begin(); ++n) {                // the state is a bit of the key: a function of the other state may lie between
        --it;
        if ((it->first & 1) == (key & 1) && key > it->first && key - it->first < it->second) return it->first;
    }
    return kUnknown;
}
void Known::add_data(uint32_t address, uint32_t bytes) {                // ranges that touch or overlap become one
    if (!bytes) return;
    uint32_t end = address + bytes;
    auto it = data.upper_bound(address);
    if (it != data.begin() && std::prev(it)->second >= address) --it;
    while (it != data.end() && it->first <= end) {
        address = std::min(address, it->first);
        end = std::max(end, it->second);
        it = data.erase(it);
    }
    data[address] = end;
}

void Walked::next(const Instr& i, std::vector<uint32_t>& out) const {
    const auto add = [&](uint32_t key) { if (const auto it = function.code.find(key & ~1u); it != function.code.end() && it->second.thumb == bool(key & 1)) out.push_back(key & ~1u); };
    const uint32_t behind = i.end() | uint32_t(i.thumb);
    const auto found = function.sites.find(i.pc);
    const Site* const site = found == function.sites.end() ? nullptr : &found->second;
    bool falls = i.cond != kAlways;
    if (site) switch (site->way) {
        case Way::Switch: for (const uint32_t t : site->targets) add(t); break;
        case Way::Jump: if (site->target != kUnknown) add(site->target); break;
        case Way::Call: if (site->back == behind) falls = true; else if (!ends.count(i.pc)) add(site->back); break;
        case Way::Return: case Way::ExceptionReturn: break;
    } else if (i.op == Op::B) add(i.target);
    else if (i.op != Op::Undefined && i.op != Op::Bkpt) falls = true;
    if (falls && !ends.count(i.pc)) add(behind);
}

Walker::Walker(const Options& options, Machine& machine, const Known& known, uint32_t key)
    : options_(options), m_(machine), image_(machine.image), known_(known), isa_(machine.image.program().isa), key_(key), start_(key & ~1u), thumb_(key & 1) {
    if (const auto it = known.sizes.find(key); it != known.sizes.end()) size_ = it->second;
}

bool Walker::outside(uint32_t pc) const {
    const uint32_t key = pc | thumb_;
    if (key == key_) return false;
    if (known_.entries.count(key) || called_.count(key)) return true;
    if (const auto it = known_.middles.find(key); it != known_.middles.end() && it->second != key_) return true;
    if (const uint32_t owner = known_.sized_owner(key); owner != kUnknown && owner != key_) return true;
    return size_ && pc - start_ >= size_;
}
bool Walker::sound(Row& row, uint32_t pc) {
    const bool data = known_.is_data(pc, thumb_ ? 2 : 4);
    if (!data && image_.code(pc)) return true;
    row.troubles.push_back({data ? Trouble::Data : Trouble::Outside, pc, row.i.pc, {}});
    return false;
}
void Walker::flow(uint32_t pc, const State& s) {
    const auto it = in_.find(pc);
    const bool fresh = it == in_.end();
    if (fresh) in_.emplace(pc, Leader{s, 0});
    else {
        Leader& leader = it->second;
        if (leader.joins > kPatience) return;                           // unknown already: nothing is less than that
        if (!m_.join(leader.in, s, pc)) return;
        if (++leader.joins > kPatience) leader.in = m_.unknown(pc);
    }
    queue(pc);
    if (fresh) if (const auto b = block_.find(pc); b != block_.end() && b->second != pc) queue(b->second);      // that block ends here now, and has something to say too
}
bool Walker::go(Row& row, uint32_t key, const State& s) {
    const uint32_t pc = key & ~1u;
    if ((key & 1) != thumb_ || outside(pc)) { row.tails.push_back(key); return false; }
    if (sound(row, pc)) { row.next.push_back(pc); flow(pc, s); }
    return true;
}

void Walker::block(uint32_t leader) {
    State s = in_.at(leader).in;
    uint32_t pc = leader;
    for (;;) {
        Row row;
        row.i = image_.instruction(pc | thumb_);
        const Instr& i = row.i;
        block_[pc] = leader;
        const Holds holds = m_.holds(s, i.cond);
        const bool maybe = holds == Holds::Maybe;
        bool on = true;
        if (i.op == Op::Undefined) {
            row.troubles.push_back({Trouble::NoInstruction, pc, pc, {}});
            on = false;
        } else if (i.op == Op::Bkpt) on = false;
        else if (holds != Holds::Never) {
            if (i.op == Op::B) on = branch(row, s, maybe);
            else if (i.op == Op::Bl || i.op == Op::Blx || i.op == Op::BlSecond || i.op == Op::BlxSecond) on = call(row, s, maybe);
            else if (i.writes_pc()) on = leave(row, s, maybe);
            else { m_.run(s, i); take_effects(row); }
        }
        if (i.loads() && i.target != kUnknown) {
            const uint32_t bytes = i.op == Op::Ldrd ? 8 : i.op == Op::Ldr ? 4 : i.op == Op::Ldrb || i.op == Op::Ldrsb ? 1 : 2;
            row.data[i.target] = bytes;
            if (i.op == Op::Ldr) row.literal = image_.read(i.target, 4);
        } else if (i.op == Op::Vldr && i.target != kUnknown) row.data[i.target] = i.wide ? 8 : 4;
        const uint32_t next = i.end();
        const bool stop = !on || outside(next) || !sound(row, next);
        if (on && outside(next)) row.tails.push_back(next | thumb_);
        else if (on && !stop) row.next.push_back(next);
        row.ends |= !on;
        rows_[pc] = std::move(row);
        if (stop) return;
        if (in_.count(next)) { flow(next, s); return; }
        pc = next;
    }
}

void Walker::once() {
    m_.forget();
    in_.clear();
    block_.clear();
    work_.clear();
    rows_.clear();
    flow(start_, m_.entry());
    std::set<uint32_t> places = labels_;
    if (const auto it = known_.ways_in.find(key_); it != known_.ways_in.end()) places.insert(it->second.begin(), it->second.end());
    for (const uint32_t key : places) if ((key & 1) == thumb_ && image_.code(key & ~1u) && (key & ~1u) != start_ && !outside(key & ~1u)) flow(key & ~1u, m_.unknown(key & ~1u));
    while (!work_.empty()) {
        const uint32_t leader = *work_.begin();
        work_.erase(work_.begin());
        block(leader);
    }
}

std::set<uint32_t> Walker::reached() const {
    std::set<uint32_t> seen;
    std::vector<uint32_t> ahead{start_};
    for (const uint32_t key : labels_) ahead.push_back(key & ~1u);
    if (const auto it = known_.ways_in.find(key_); it != known_.ways_in.end()) for (const uint32_t key : it->second) ahead.push_back(key & ~1u);
    while (!ahead.empty()) {
        const uint32_t pc = ahead.back();
        ahead.pop_back();
        const auto row = rows_.find(pc);
        if (row == rows_.end() || !seen.insert(pc).second) continue;
        ahead.insert(ahead.end(), row->second.next.begin(), row->second.next.end());
    }
    return seen;
}
bool Walker::runs_out(uint32_t pc) const {
    for (int n = 0; n < 16; ++n) {
        const Instr i = image_.instruction(pc | thumb_);
        if (i.op == Op::Undefined || known_.is_data(pc, i.size)) return false;
        if (i.writes_pc() && i.cond == kAlways) return true;
        pc = i.end();
    }
    return false;
}

bool Walker::look_again() {
    const std::set<uint32_t> code = reached();
    std::unordered_set<uint32_t> data;                                  // halfwords
    bool link = false, stack = false;
    std::vector<uint32_t> stored;
    uint32_t last = start_;
    for (const uint32_t pc : code) {
        const Row& row = rows_.at(pc);
        for (const auto& [at, bytes] : row.data) for (uint32_t a = at & ~1u; a < at + bytes; a += 2) data.insert(a);
        link |= row.saves_link;
        stack |= row.saves_stack;
        stored.insert(stored.end(), row.stored.begin(), row.stored.end());
        last = std::max(last, row.i.end());
    }
    bool changed = false;
    for (const uint32_t pc : code) {
        const Row& row = rows_.at(pc);
        const bool calls = row.i.op == Op::Bl || row.i.op == Op::Blx || (row.site && row.site->way == Way::Call);
        // What this function calls is another one, also where it was reached by a jump before.
        if (calls) for (const uint32_t key : row.calls) if (key != key_ && code.count(key & ~1u) && (key & 1) == thumb_) changed |= called_.insert(key).second;
        if (!calls || row.ends) continue;
        // Data behind a call: it does not come back.
        uint32_t next = row.i.end();
        for (int n = 0; n < 2; ++n) {
            if (data.count(next) || known_.is_data(next, 2)) { changed |= silent_.insert(pc).second; break; }
            const Instr i = image_.instruction(next | thumb_);
            if (!is_filler(i)) break;
            next = i.end();
        }
    }
    // A place behind the code whose address went into memory together with the stack pointer: where the function comes back to when somebody loads what it has saved.
    if (link && stack) for (const uint32_t address : stored) {
        const uint32_t key = address & 1 ? address : thumb_ ? address | 1 : address & ~3u, pc = key & ~1u;
        if ((key & 1) == thumb_ && pc > start_ && pc < last + 64 && !data.count(pc) && !outside(pc) && runs_out(pc)) changed |= labels_.insert(key).second;
    }
    return changed;
}

Walked Walker::collect() {
    Walked w;
    CodeFunction& f = w.function;
    f.key = key_;
    const std::set<uint32_t> code = reached();
    std::unordered_map<uint32_t, uint32_t> data;                        // halfwords of literals and tables, and who reads them
    for (const uint32_t pc : code) for (const auto& [at, bytes] : rows_.at(pc).data) for (uint32_t a = at & ~1u; a < at + bytes; a += 2) data.emplace(a, pc);
    uint32_t call = kUnknown, misread = kUnknown;                       // the last call before it; the end of data that was already complained about
    for (const uint32_t pc : code) {
        const Row& row = rows_.at(pc);
        const Instr& i = row.i;
        f.code.emplace(pc, i);
        if (row.site) f.sites.emplace(pc, *row.site);
        for (const auto& [at, bytes] : row.data) { uint32_t& n = f.data[at]; n = std::max(n, bytes); }
        if (row.table) for (const auto& [at, bytes] : row.data) if (bytes == 4) w.tables.insert(at);
        f.landings.insert(row.landings.begin(), row.landings.end());
        w.calls.insert(row.calls.begin(), row.calls.end());
        w.tails.insert(row.tails.begin(), row.tails.end());
        w.maybe.insert(row.maybe.begin(), row.maybe.end());
        if (row.literal) w.literals.insert(*row.literal);
        if (row.unknown) w.unknown.insert(pc);
        if (row.ends && (i.cond != kAlways || (row.site && row.site->way == Way::Call))) w.ends.insert(pc);
        w.troubles.insert(w.troubles.end(), row.troubles.begin(), row.troubles.end());
        w.exits |= row.exits;
        w.by_link |= row.by_link;
        w.by_frame |= row.by_frame;
        w.saves_link |= row.saves_link;
        w.saves_stack |= row.saves_stack;
        w.away |= row.away;
        for (const uint32_t address : row.stored) if (leads_to_code(image_, address) && !labels_.count(address | thumb_)) w.maybe.insert(address);
        for (uint32_t a = pc; a < i.end(); a += 2) {
            if (!data.count(a)) continue;
            if (a != misread) w.troubles.push_back({Trouble::OwnData, a, call == kUnknown ? pc : call, {}});         // once for a pool
            misread = a + 2;
        }
        if (row.site && row.site->way == Way::Call) call = pc;
    }
    for (const uint32_t key : labels_) if (f.code.count(key & ~1u)) f.landings.insert(key);
    if (const auto it = known_.ways_in.find(key_); it != known_.ways_in.end()) for (const uint32_t key : it->second) if (f.code.count(key & ~1u)) f.landings.insert(key);
    f.landings.erase(key_);
    if (const auto first = f.code.find(start_); first != f.code.end() && first->second.op == Op::Bx && first->second.rm < 14 && first->second.cond == kAlways) f.through = first->second.rm;
    return w;
}

Walked Walker::run() {
    for (int round = 0; round < 6; ++round) {
        once();
        if (!look_again()) break;
    }
    return collect();
}

}  // namespace nue::legacy::arm::tool::a32
