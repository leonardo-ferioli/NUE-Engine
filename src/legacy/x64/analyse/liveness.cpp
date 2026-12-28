// Which status flags each instruction really has to compute (program.h): of the flags it writes, the ones that somebody reads before they are written again.
//
// Backwards over the steps of a function until nothing changes. A flag that an instruction leaves undefined counts as written; one that it may leave alone (a
// shift by a register whose count is 0, a repeated compare of no bytes) does not end the life of the flag before it.
//
// Between functions: neither calling convention keeps a flag over a call or a return, but the pieces of a function that a compiler cut in two do pass them,
// and so do functions written by hand that answer in the carry. So a jump that leaves the function keeps what its target reads first, a call keeps what the
// callee reads before it writes, and what a caller reads behind a direct call is alive at the callee's return. The whole image is solved for these three
// together; most functions need one pass, because they read no flag of anybody.
#include "uses.h"

#include <memory>
#include <set>
#include <vector>

namespace nue::x64recomp {
namespace {

// The six flags in a byte: CF PF AF ZF SF where the processor has them, OF in bit 1.
constexpr uint8_t kAll = 0xD7;
uint8_t packed(uint32_t flags) { return static_cast<uint8_t>((flags & 0xD5) | (flags >> 10 & 2)); }
uint32_t unpacked(uint8_t flags) { return (flags & 0xD5u) | (flags & 2u) << 10; }

struct Effect { uint8_t reads = 0, writes = 0, ends = 0; };         // `ends`: written whatever happens

Effect effect_of(const Decoded& d) {
    Effect e;
    e.reads = packed(d.flags_read());
    e.writes = e.ends = packed(d.flags_written());
    const auto count = [&](unsigned operand) -> int {                 // of a shift, as the processor masks it; -1: in cl
        if (operand >= d.info.operand_count || d.operands[operand].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) return -1;
        return static_cast<int>(d.operands[operand].imm.value.u & (d.operands[0].size == 64 ? 63 : 31));
    };
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_SHL: case ZYDIS_MNEMONIC_SHR: case ZYDIS_MNEMONIC_SAR: case ZYDIS_MNEMONIC_ROL: case ZYDIS_MNEMONIC_ROR:
        if (const int n = count(1); n <= 0) { e.ends = 0; if (n == 0) e.writes = 0; }
        break;
    case ZYDIS_MNEMONIC_RCL: case ZYDIS_MNEMONIC_RCR:                 // with 8 and 16 bits the count goes round once more, and can be 0 after all
        if (const int n = count(1); n != 1) { e.ends = 0; if (n == 0) e.writes = 0; }
        break;
    case ZYDIS_MNEMONIC_SHLD: case ZYDIS_MNEMONIC_SHRD:
        if (const int n = count(2); n <= 0) { e.ends = 0; if (n == 0) e.writes = 0; }
        break;
    case ZYDIS_MNEMONIC_CMPSB: case ZYDIS_MNEMONIC_CMPSW: case ZYDIS_MNEMONIC_CMPSD: case ZYDIS_MNEMONIC_CMPSQ:
    case ZYDIS_MNEMONIC_SCASB: case ZYDIS_MNEMONIC_SCASW: case ZYDIS_MNEMONIC_SCASD: case ZYDIS_MNEMONIC_SCASQ:
        e.reads = 0;                                                  // the zero flag that repe looks at is its own
        if (d.info.attributes & (ZYDIS_ATTRIB_HAS_REP | ZYDIS_ATTRIB_HAS_REPE | ZYDIS_ATTRIB_HAS_REPNE)) e.ends = 0;
        break;
    case ZYDIS_MNEMONIC_PUSHF: case ZYDIS_MNEMONIC_PUSHFD: case ZYDIS_MNEMONIC_PUSHFQ: e.reads = kAll; break;
    case ZYDIS_MNEMONIC_LAHF: e.reads = packed(kStatusFlags & ~uint32_t(kOF)); break;
    case ZYDIS_MNEMONIC_SYSCALL: e.ends = 0; break;                   // the port's own code answers, in the carry or not at all
    case ZYDIS_MNEMONIC_INT: e.reads = kAll; e.ends = 0; break;
    default: break;
    }
    return e;
}

// Two answers in one: the low byte is what is alive, the high byte the same without what only a jump to an unknown place could read. The second is what a
// function asks of its callers: a function that ends in a virtual call would else keep every flag of every caller alive.
using State = uint16_t;
constexpr State both(uint8_t flags) { return static_cast<State>(flags | flags << 8); }

class Liveness {
public:
    Liveness(const Program& program, Program* whole) : p_(program), whole_(whole) {}

    struct Entry { uint32_t flags, call_flags; };

    // Fills Step::live_flags. The answer: what the function reads of the flags it is entered with.
    Entry solve(Function& f) {
        const size_t n = f.steps.size();
        if (n == 0) return {kStatusFlags, 0};
        effects_.resize(n);
        exits_.assign(n, 0);
        jumps_.assign(n, kNowhere);
        alive_.assign(n, 0);
        const uint8_t at_return = p_.config.flags_dead_at_calls && !f.flags_cross_calls ? packed(f.given_flags) : kAll;
        const State at_calls = p_.config.flags_dead_at_calls && !f.flags_cross_calls ? 0 : both(kAll);
        bool loops = false;
        for (size_t i = 0; i < n; ++i) {
            const Step& s = f.steps[i];
            Decoded d;
            effects_[i] = decode(p_.image, s.rva, d) ? effect_of(d) : Effect{kAll, 0, 0};
            State& exit = exits_[i];
            switch (s.flow) {
            case Flow::Return: exit = both(at_return); break;
            case Flow::TailCall: exit = passed_on(f, s.target); break;
            case Flow::TailIndirect: exit = s.import ? at_calls : static_cast<State>(kAll | at_calls); break;       // an import is a function like any other
            case Flow::Switch: exit = targets_outside(f, s); break;
            case Flow::Call: exit = static_cast<State>(at_calls | asked_by(s.target)); break;
            case Flow::CallIndirect: exit = at_calls; break;
            case Flow::Jump: case Flow::Branch:
                if (const Step* to = f.at(s.target)) { jumps_[i] = static_cast<uint32_t>(to - f.steps.data()); loops = loops || jumps_[i] <= i; }
                else exit = passed_on(f, s.target);
                break;
            default: break;
            }
            if (s.falls_through() && (i + 1 == n || f.steps[i + 1].rva != s.next())) {
                if (const Step* to = f.at(s.next())) loops = loops || to <= &s;
                else if (s.flow != Flow::Call && s.flow != Flow::CallIndirect) exit = static_cast<State>(exit | passed_on(f, s.next()));
            }
            loops = loops || s.flow == Flow::Switch;
        }
        while (pass(f) && loops) {}
        const Step* first = f.at(f.rva);
        const State entered = first ? alive_[static_cast<size_t>(first - f.steps.data())] : both(kAll);
        return {unpacked(static_cast<uint8_t>(entered)), unpacked(static_cast<uint8_t>(entered >> 8))};
    }

    // The functions whose answer depends on one that changed: by what they give back (`given`).
    std::vector<uint64_t> given;

private:
    static constexpr uint32_t kNowhere = ~0u;

    bool pass(Function& f) {
        bool changed = false;
        const size_t n = f.steps.size();
        for (size_t i = n; i-- != 0;) {
            Step& s = f.steps[i];
            const Effect& e = effects_[i];
            State out = 0;                                                            // alive behind it
            if (jumps_[i] != kNowhere) out = alive_[jumps_[i]];
            if (s.flow == Flow::Switch)
                if (const JumpTable* t = table_of(f, s.rva))
                    for (const uint64_t rva : t->targets)
                        if (const Step* to = f.at(rva)) out = static_cast<State>(out | alive_[static_cast<size_t>(to - f.steps.data())]);
            if (s.falls_through()) {
                if (i + 1 < n && f.steps[i + 1].rva == s.next()) out = static_cast<State>(out | alive_[i + 1]);
                else if (const Step* to = f.at(s.next())) out = static_cast<State>(out | alive_[static_cast<size_t>(to - f.steps.data())]);
            }
            State in;
            if (s.flow == Flow::Call || s.flow == Flow::CallIndirect) {
                // The callee writes flags as it likes; what is alive behind the call is what it answers in them.
                if (s.flow == Flow::Call && s.returns) give(s.target, static_cast<uint8_t>(out));
                in = exits_[i];
                s.live_flags = 0;
            } else {
                out = static_cast<State>(out | exits_[i]);
                in = static_cast<State>((out & ~both(e.ends)) | both(e.reads));
                s.live_flags = unpacked(static_cast<uint8_t>(out & e.writes));
            }
            if (in != alive_[i]) { alive_[i] = in; changed = true; }
        }
        return changed;
    }

    // A jump to another function: what that one reads first. It returns to our caller, so it owes what we owe.
    State passed_on(const Function& f, uint64_t rva) {
        const Function* g = p_.function_at(rva);
        if (!g || !g->host_symbol.empty()) return both(kAll);
        give(rva, packed(f.given_flags));
        return static_cast<State>(packed(g->entry_flags) | packed(g->call_flags) << 8);
    }

    State asked_by(uint64_t callee) const {
        const Function* g = p_.function_at(callee);
        if (!g || !g->host_symbol.empty()) return 0;
        return both(g->flags_cross_calls ? kAll : packed(g->call_flags));
    }

    State targets_outside(const Function& f, const Step& s) {
        const JumpTable* t = table_of(f, s.rva);
        State all = !t || !t->bounded ? static_cast<State>(kAll) : State(0);
        if (t)
            for (const uint64_t rva : t->targets)
                if (!f.at(rva)) all = static_cast<State>(all | passed_on(f, rva));
        return all;
    }

    void give(uint64_t rva, uint8_t flags) {
        if (!whole_ || flags == 0) return;
        Function* g = whole_->function_at(rva);
        if (!g || (packed(g->given_flags) | flags) == packed(g->given_flags)) return;
        g->given_flags |= unpacked(flags);
        given.push_back(rva);
    }

    const Program& p_;
    Program* whole_;                          // null: one function alone, nothing is said to the others
    std::vector<Effect> effects_;
    std::vector<State> exits_, alive_;        // what is alive at the exits of a step; before each step
    std::vector<uint32_t> jumps_;
};

}  // namespace

void compute_flag_liveness(const Program& program, Function& function) { Liveness(program, nullptr).solve(function); }

void compute_flag_liveness(Program& program) {
    std::set<uint64_t> open;
    for (auto& [rva, f] : program.functions) {
        f.entry_flags = f.host_symbol.empty() ? 0u : uint32_t(kStatusFlags);
        f.call_flags = f.given_flags = 0;
        open.insert(open.end(), rva);
    }
    std::unique_ptr<Users> users;                                     // made when it is needed first
    Liveness liveness(program, &program);
    while (!open.empty()) {
        const uint64_t rva = *open.begin();
        open.erase(open.begin());
        Function& f = *program.function_at(rva);
        if (!f.host_symbol.empty()) continue;
        const Liveness::Entry entry = liveness.solve(f);
        for (const uint64_t other : liveness.given) open.insert(other);
        liveness.given.clear();
        if ((entry.flags | f.entry_flags) == f.entry_flags && (entry.call_flags | f.call_flags) == f.call_flags) continue;
        f.entry_flags |= entry.flags;
        f.call_flags |= entry.call_flags;
        if (!users) users = std::make_unique<Users>(program);
        users->each(rva, [&](uint64_t user) { open.insert(user); });
    }
}

}  // namespace nue::x64recomp
