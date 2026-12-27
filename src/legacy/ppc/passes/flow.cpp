#include "passes/flow.hpp"

#include <algorithm>
#include <unordered_set>

namespace nue::legacy::ppc::tool::passes {
namespace {

// The registers of a function that stays in the context are not followed: it reads all it names.
class Solver {
public:
    Solver(std::vector<Body>& bodies, Flow& flow) : b_(bodies), f_(flow), scratch_((flow.local & flow.abi.scratch()) | link()), waiting_(bodies.size(), false) {}
    void run() {
        clobbers();
        f_.arguments = f_.abi.arguments & f_.local;
        for (Body& b : b_) b.results = b.clobbers & f_.abi.kept;        // a caller without a name counts on these
        for (size_t n = b_.size(); n-- != 0;) wait(int32_t(n));
        while (!work_.empty()) {
            const int32_t n = work_.back();
            work_.pop_back();
            waiting_[size_t(n)] = false;
            solve(b_[size_t(n)]);
        }
        for (Body& b : b_) if (!b.in_context) dirty(b);
    }

private:
    Regs link() const { return f_.link ? one(kLr) : Regs{}; }
    void wait(int32_t n) { if (!waiting_[size_t(n)]) { waiting_[size_t(n)] = true; work_.push_back(n); } }

    void clobbers() {
        std::vector<int32_t> work;
        for (size_t n = 0; n < b_.size(); ++n) {
            Body& b = b_[n];
            b.clobbers = (b.unknown ? b.def | scratch_ : b.def) - b.kept;
            for (const int32_t c : b.callees) b_[size_t(c)].callers.push_back(int32_t(n));
            work.push_back(int32_t(n));
        }
        while (!work.empty()) {
            const Body& g = b_[size_t(work.back())];
            work.pop_back();
            for (const int32_t c : g.callers) {
                Body& b = b_[size_t(c)];
                const Regs more = b.clobbers | (g.clobbers - b.kept);
                const bool mode = b.changes_mode || g.changes_mode;
                if (more == b.clobbers && mode == b.changes_mode) continue;
                b.clobbers = more;
                b.changes_mode = mode;
                work.push_back(c);
            }
        }
    }

    void read_afterwards(int32_t callee, const Regs& r) {
        Body& g = b_[size_t(callee)];
        const Regs more = g.results | (r & g.clobbers);
        if (more == g.results) return;
        g.results = more;
        wait(callee);
    }
    void read_after_unknown(const Regs& r) {
        const Regs more = f_.indirect_results | ((r & scratch_) - f_.abi.results);
        if (more == f_.indirect_results) return;
        f_.indirect_results = more;
        for (size_t n = 0; n < b_.size(); ++n) if (b_[n].taken) wait(int32_t(n));
    }
    void entered(Body& b, const Regs& hard, const Regs& soft) {
        const Regs h = b.hard_in | hard, s = b.soft_in | soft;
        if (h == b.hard_in && s == b.soft_in) return;
        b.hard_in = h;
        b.soft_in = s;
        for (const int32_t c : b.callers) wait(c);
        if (!b.taken) return;
        // Of a function kept in the context only the scratch registers of hand-written calls count here: it names many more than it takes.
        const Regs wanted = h & scratch_ & (b.in_context ? kSystemCall : f_.local);
        if (f_.arguments.holds(wanted)) return;
        f_.arguments |= wanted;
        for (size_t n = 0; n < b_.size(); ++n) if (b_[n].unknown) wait(int32_t(n));
    }

    void solve(Body& b) {
        if (b.taken) b.results |= f_.indirect_results & b.clobbers;
        if (b.in_context) {
            Regs hard = b.named | link(), soft = b.unknown ? f_.arguments | (kSystemCall & f_.local) : Regs{};
            for (const int32_t c : b.callees) { hard |= b_[size_t(c)].hard_in; soft |= b_[size_t(c)].soft_in; }
            for (const int32_t c : b.callees) read_afterwards(c, hard | b.results);
            return entered(b, hard - b.kept, soft);
        }
        lines(b);
        for (const Node& n : b.nodes) {
            if (n.does == Does::Call) read_afterwards(n.callee, n.hard_after);
            else if (n.does == Does::Tail) read_afterwards(n.callee, b.results);
            else if (n.does == Does::CallUnknown) read_after_unknown(n.hard_after);
            else if (n.does == Does::TailUnknown) read_after_unknown(b.results);
        }
        if (b.nodes.empty()) return;
        // A register that b gives back passes through the context, untouched, to a function that b goes on in.
        Regs through;
        for (const Node& n : b.nodes) if (n.does == Does::Tail) through |= b_[size_t(n.callee)].hard_in & b.kept;
        entered(b, before_[0].hard | through, before_[0].soft);
    }

    struct Live { Regs hard, soft; };
    // Backwards over the nodes until nothing changes.
    void lines(Body& b) {
        before_.assign(b.nodes.size(), {});
        for (bool again = true; again;) {
            again = false;
            for (size_t k = b.nodes.size(); k-- != 0;) {
                Node& n = b.nodes[k];
                Live after;
                const auto add = [&](size_t to) { after.hard |= before_[to].hard; after.soft |= before_[to].soft; };
                if (n.next && k + 1 < b.nodes.size()) add(k + 1);
                for (const uint32_t to : n.to) add(to);
                n.hard_after = after.hard;
                n.soft_after = after.soft;
                const Live now = across(b, n, after);
                if (now.hard == before_[k].hard && now.soft == before_[k].soft) continue;
                before_[k] = now;
                again = true;
            }
        }
    }
    Live across(const Body& b, const Node& n, Live a) const {
        const Regs& results = f_.abi.results;
        switch (n.does) {
            case Does::Nothing: case Does::Mode: case Does::Unit: case Does::Trap: break;
            case Does::Call: {
                const Body& g = b_[size_t(n.callee)];
                a.hard = (a.hard - g.clobbers) | g.hard_in | link();
                a.soft = (a.soft - g.clobbers) | g.soft_in;
                break;
            }
            // Registers that the callee might leave alone have to be in the context before it, too. What an earlier call left is no argument.
            case Does::CallUnknown:
                a.hard = (a.hard - results) | link();
                a.soft = (a.soft - scratch_) | f_.arguments;
                break;
            case Does::Syscall:
                a.hard = a.hard - one(kGpr + 3);
                a.soft |= kSystemCall & f_.local;
                break;
            case Does::Helper:
                a.hard = (a.hard - n.gives) | n.needs;
                a.soft = a.soft - n.gives;
                break;
            case Does::Tail: {
                const Body& g = b_[size_t(n.callee)];
                a = {((g.hard_in | (b.results - g.clobbers)) - b.kept) | link(), g.soft_in};
                break;
            }
            case Does::TailUnknown: a = {(b.results - results) | link(), f_.arguments}; break;
            case Does::Return: a = {b.results, results & b.clobbers}; break;
            case Does::Stop: a = {link(), {}}; break;                   // the message has LR in it
        }
        return {(a.hard - n.kill) | n.use, (a.soft - n.kill) | n.home};
    }

    // Forwards: where a local may be newer than the context.
    void dirty(Body& b) const {
        std::vector<bool> reached(b.nodes.size(), false);
        std::vector<uint32_t> work;
        if (b.nodes.empty()) return;
        reached[0] = true;
        work.push_back(0);
        while (!work.empty()) {
            const uint32_t k = work.back();
            work.pop_back();
            const Node& n = b.nodes[k];
            Regs after = n.dirty | (n.def - b.kept);
            if (n.does != Does::Nothing && n.does != Does::Trap) {      // a trap copies only when it is taken
                after = after - copies_at(b_, f_, b, n).out;
                if (n.does == Does::Call) after = after - b_[size_t(n.callee)].clobbers;
                else if (n.does == Does::CallUnknown || n.does == Does::Syscall) after = after - scratch_;
                else if (n.does == Does::Helper) after = after - n.gives;
            }
            const auto go = [&](uint32_t to) {
                if (to >= b.nodes.size()) return;
                const Regs merged = b.nodes[to].dirty | after;
                if (reached[to] && merged == b.nodes[to].dirty) return;
                b.nodes[to].dirty = merged;
                reached[to] = true;
                work.push_back(to);
            };
            if (n.next) go(k + 1);
            for (const uint32_t to : n.to) go(to);
        }
    }

    std::vector<Body>& b_;
    Flow& f_;
    const Regs scratch_;
    std::vector<bool> waiting_;
    std::vector<int32_t> work_;
    std::vector<Live> before_;          // of the body that is being solved
};
}  // namespace

Copies copies_at(const std::vector<Body>& bodies, const Flow& f, const Body& b, const Node& n) {
    Copies c;
    // A result that b only hands on stays where the callee put it, unless b has a number of its own for the same register on another way.
    const Regs scratch = f.local & f.abi.scratch(), read = n.hard_after | (n.soft_after & f.abi.results & b.def);
    const Body* const g = n.callee >= 0 ? &bodies[size_t(n.callee)] : nullptr;
    switch (n.does) {
        case Does::Nothing: case Does::Mode: case Does::Unit: case Does::Stop: break;
        case Does::Call:
            c.out = g->hard_in | g->soft_in;
            c.in = g->clobbers & read;
            c.lent = (g->hard_in | g->clobbers) & b.kept & (b.named | b.saved) & f.local;
            break;
        case Does::CallUnknown:
            c.out = f.arguments | (n.hard_after & scratch);
            c.in = scratch & read;
            break;
        case Does::Syscall:
            c.out = scratch;
            c.in = scratch & read;
            break;
        case Does::Trap: c.out = scratch; break;
        case Does::Helper:
            c.out = n.needs;
            c.in = n.gives;                                             // whether or not anybody seems to read it: of mfcr the reader does not say all (line.cpp)
            break;
        case Does::Tail: c.out = g->hard_in | g->soft_in | ((b.results | f.abi.results) - g->clobbers); break;
        case Does::TailUnknown: c.out = f.arguments | b.results | f.abi.results; break;
        case Does::Return: c.out = b.results | f.abi.results; break;
    }
    // What a function never names is in the context all the time. A register that it gives back is only ever lent.
    c.out = c.out & n.dirty & b.named & f.local;
    c.out = c.out - b.kept;
    c.in = ((c.in & b.named) - b.kept) & f.local;
    return c;
}

void find_flow(std::vector<Body>& bodies, Flow& flow) { Solver(bodies, flow).run(); }

std::vector<bool> find_taken(const Unit& unit, const std::vector<Body>& bodies) {
    std::unordered_set<uint32_t> named;
    for (const CodePointer& c : unit.program.pointers) named.insert(c.target);
    named.insert(unit.program.entry);
    for (const Section& s : unit.program.sections)
        for (uint32_t at = 0; at + 4 <= s.bytes.size(); at += 4) {
            const uint32_t v = uint32_t(s.bytes[at]) << 24 | uint32_t(s.bytes[at + 1]) << 16 | uint32_t(s.bytes[at + 2]) << 8 | s.bytes[at + 3];
            if (unit.functions.contains(v)) named.insert(v);
        }
    for (const Body& b : bodies) {                                      // lis and addi or ori, read in the order they lie in memory
        const Function& f = *b.function;
        uint32_t high[32] = {};
        for (uint32_t at = f.address; at < f.address + f.size; at += 4) {
            const Insn i = unit.insn(at);
            if (i.op == Op::addis) high[i.rd()] = (i.ra() == 0 ? 0 : high[i.ra()]) + (i.uimm() << 16);
            else if (i.op == Op::addi && i.ra() != 0) named.insert(high[i.ra()] + uint32_t(i.simm()));
            else if (i.op == Op::ori) named.insert(high[i.rd()] | i.uimm());
            else if (i.op == Op::oris) high[i.ra()] |= i.uimm() << 16;
        }
    }
    std::vector<bool> taken(bodies.size(), false);
    for (size_t n = 0; n < bodies.size(); ++n) {
        const Function& f = *bodies[n].function;
        taken[n] = named.contains(f.address) || std::any_of(f.entries.begin(), f.entries.end(), [&](uint32_t e) { return named.contains(e); });
    }
    return taken;
}

}  // namespace nue::legacy::ppc::tool::passes
