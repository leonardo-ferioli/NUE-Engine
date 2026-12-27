#include "analyse/flow.hpp"

#include "analyse/shapes.hpp"

#include <utility>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr uint32_t kPatience = 8;                       // visits of a block before limits that still move are given up
constexpr uint64_t kSteps = 200;                        // for each instruction of the function. Loops take three to five
}  // namespace

void Flow::enter(uint32_t to, const State& s) {
    if (!inside(to)) return;
    const auto [node, first] = nodes_.try_emplace(to);
    if (first) node->second.in = s;
    else if (!machine_.join(node->second.in, s, to, node->second.visits > kPatience)) return;
    waiting_.insert(to);
}

// Through a block, and with go(address, state) to whatever follows it.
void Flow::walk(uint32_t from, State s, const See& see, const Go& go) const {
    for (uint32_t at = from; inside(at); at += 4) {
        if (at != from && code_.is(at, kBlock)) return go(at, s);
        const Insn i = code_.at(at);
        ++steps_;
        if (see) see(i, s);
        switch (i.op) {
            case Op::b: case Op::bc: {
                if (i.link()) { machine_.call(s, i); break; }
                const bool known = !unit_.linked.contains(at);
                if (ends(i)) return known ? go(unit_.branch_target(i), s) : void();
                State taken = s;
                machine_.refine(taken, i, true);
                if (known) go(unit_.branch_target(i), taken);
                machine_.refine(s, i, false);
                return go(at + 4, s);
            }
            case Op::bclr: case Op::bcctr: {
                if (i.link()) { machine_.call(s, i); break; }
                if (const auto t = tables_.find(at); t != tables_.end()) {
                    std::set<uint32_t> labels(t->second.labels.begin(), t->second.labels.end());
                    for (const uint32_t label : labels) go(label, s);
                }
                if (ends(i)) return;
                machine_.refine(s, i, false);
                return go(at + 4, s);
            }
            case Op::rfi: case Op::rfid: return;
            default: machine_.step(s, i);
        }
    }
}

bool Flow::run(const std::vector<uint32_t>& roots) {
    enter(start_, machine_.entry());
    for (const uint32_t root : roots) enter(root, machine_.anywhere(root));
    const uint64_t most = kSteps * ((end_ - start_) / 4) + 1000;
    const Go go = [this](uint32_t to, const State& s) { enter(to, s); };
    while (!waiting_.empty()) {
        if (steps_ > most) { nodes_.clear(); waiting_.clear(); return false; }
        const uint32_t at = *waiting_.begin();
        waiting_.erase(waiting_.begin());
        Node& node = nodes_.at(at);
        ++node.visits;
        walk(at, node.in, {}, go);
    }
    return true;
}

void Flow::each(const See& see) const {
    const Go nowhere = [](uint32_t, const State&) {};
    for (const auto& [at, node] : nodes_) walk(at, node.in, see, nowhere);
}

}  // namespace nue::legacy::ppc::tool::analysis
