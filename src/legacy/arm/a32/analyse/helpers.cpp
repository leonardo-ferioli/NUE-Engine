// Calls whose callee reads a table that lies behind them, and comes back at one of its places: __ARM_common_switch8_thumb and its relatives of ARM's compiler (__switch8,
// __switch16, __switch32), __gnu_thumb1_case_uqi, sqi, uhi, shi and si of GCC, and what people wrote themselves. None of them is known by its bytes: the callee is run with
// the values of the caller and the address behind the call in lr, on each way through it, and where it goes says what the table is.
#include "a32/analyse/walk.hpp"

#include <utility>

namespace nue::legacy::arm::tool::a32 {
namespace {

// Does it read memory at an address made from lr, before anything else happens?
bool reads_behind_call(const Image& image, uint32_t key) {
    uint32_t links = 1u << 14;                                          // registers that hold such an address
    const auto link = [&](int n) { return n >= 0 && (links >> n & 1); };
    for (int n = 0; n < 12; ++n) {
        const Instr i = image.instruction(key);
        if (i.op == Op::Undefined || i.op == Op::Svc || i.op == Op::Bl || i.op == Op::Blx) return false;
        if (i.op == Op::Bx && i.rm == 15) { key = i.pc_read() & ~3u; continue; }
        if (i.loads() && (link(i.rn) || link(i.rm))) return true;
        if (i.data() && !i.compares() && i.rd < 15 && (link(i.rn) || link(i.rm))) links |= 1u << i.rd;
        if (i.writes_pc() && i.cond == kAlways) return false;
        key = i.end() | uint32_t(i.thumb);
    }
    return false;
}

struct Trusting {                                                       // tables in code count, also where the program could write
    Machine& m;
    explicit Trusting(Machine& machine, Reads& reads) : m(machine) { m.trust = true; m.reads = &reads; }
    ~Trusting() { m.trust = false; m.reads = nullptr; m.effects = {}; }
    Trusting(const Trusting&) = delete;
    Trusting& operator=(const Trusting&) = delete;
};

}  // namespace

std::optional<Table> Walker::table_behind(uint32_t callee, const State& s, uint32_t back) {
    if (!reads_behind_call(image_, callee)) return std::nullopt;
    struct Path { State s; uint32_t key; };
    std::vector<Path> paths{{s, callee}};
    paths[0].s.r[14] = m_.pool.constant(back, true);
    Table all;
    std::vector<uint32_t> rest;                                         // where it goes whatever the index is: the default
    const Trusting trusting(m_, all.reads);
    for (uint32_t steps = 0; !paths.empty();) {
        Path p = std::move(paths.back());
        paths.pop_back();
        for (;;) {
            if (++steps > 256 || paths.size() > 16) return std::nullopt;
            const Instr i = image_.instruction(p.key);
            const uint32_t behind = i.end() | uint32_t(i.thumb);
            if (i.op == Op::Undefined || i.op == Op::Svc || i.op == Op::Bl || i.op == Op::Blx || i.op == Op::Rfe || (i.writes_pc() && i.data() && i.s)) return std::nullopt;
            const Holds holds = m_.holds(p.s, i.cond);
            if (holds == Holds::Never) { p.key = behind; continue; }
            if (holds == Holds::Maybe) {                                // both, each with what the condition says about it
                Path other = p;
                m_.assume(other.s, i.cond ^ 1u);
                other.key = behind;
                paths.push_back(std::move(other));
                m_.assume(p.s, i.cond);
            }
            if (i.op == Op::B) { p.key = i.target; continue; }
            const Value to = m_.step(p.s, i);
            if (!i.writes_pc()) { p.key = behind; continue; }
            if (!to) return std::nullopt;
            if (to->constant()) {
                const uint32_t key = key_of(i, isa_, to->number());
                if (i.op == Op::Bx && i.rm == 15) { p.key = key; continue; }
                if (!leads_to_code(image_, key)) return std::nullopt;
                rest.push_back(key);
                break;
            }
            const std::optional<Table> table = find_table(m_, p.s, i, to);
            if (!table || table->reads.empty()) return std::nullopt;
            all.targets.insert(all.targets.end(), table->targets.begin(), table->targets.end());
            all.reads.insert(table->reads.begin(), table->reads.end());
            all.counted &= table->counted;
            break;
        }
    }
    if (all.targets.empty()) return std::nullopt;
    all.targets.insert(all.targets.end(), rest.begin(), rest.end());
    return all;
}

}  // namespace nue::legacy::arm::tool::a32
