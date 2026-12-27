// Which flags somebody reads. The idea and the safe rules are those of ndskit's `_liveness` (recomp/emit.py, MIT, Copyright (c) 2026 Samuele Voltan, commit 3d7135b;
// licenses/ndskit-MIT.txt): backwards over the function, one bit for each flag, until nothing changes. NUE's adds what the whole program shows about calls and returns.
//
// A set has eight bits here. The lower four are flags that are read for certain further on. The upper four are flags that reach a return without being written again:
// whether those are read is a question about the callers. So one pass over a function says what it reads itself (the lower half at its start), what it hands through
// (the upper half), and, once the callers are known, what is live inside it.
//
//   a call of a function of this program   reads what the callee reads, and what the callee hands through and the code after the call reads
//   any other call, a jump to a place that the tool does not know, a system call      reads all four
//   a return                               reads what the code after the calls of this function reads, but all four when
//                                            - nothing in the program calls it: whoever does is not here to be asked
//                                            - its address stands in the program as a word: it may be called through a register
//                                            - it ends in a comparison that nothing in it reads: a function that answers in the flags (__aeabi_cdcmple and its like)
//   a poll                                 reads nothing of its own: an interrupt there saves the status register and brings it back, and a guest thread that is switched
//                                          away goes on at the same place. A flag that nobody reads after that place is not missed
#include "a32/passes/passes.hpp"

#include <deque>
#include <unordered_map>
#include <unordered_set>

namespace nue::legacy::arm::tool::a32 {
namespace {

constexpr uint8_t kAll = 0x0F, kReturned = 0xF0;
constexpr uint8_t both(uint32_t flags) { return uint8_t(flags | flags << 4); }

struct Node {
    uint8_t reads = 0, kills = 0;       // kills: in both halves
    uint8_t outside = 0;                // read where the guest goes when it leaves the function here
    int32_t next = -1;                  // the node that it falls to
    std::vector<int32_t> to;            // the nodes that it jumps to
    int32_t callee = -1;                // number of a function that it calls or jumps to
    bool tail = false;                  // it does not come back from there
    int32_t back = -1;                  // the node after the call; -1: outside
};
struct Flow {
    std::vector<Node> nodes;            // in the order of the code
    std::vector<uint8_t> live;          // before each node
    int32_t entry = -1;
    bool answers = false;               // in the flags: see above
};
using Numbers = std::unordered_map<uint32_t, int32_t>;                  // of the functions, by key

Flow flow_of(const CodeFunction& f, const Analysis& analysis, const Image& image, const Numbers& numbers) {
    Flow flow;
    std::map<uint32_t, int32_t> index;
    for (const auto& [pc, i] : f.code) index.emplace(pc, int32_t(index.size()));
    const auto at = [&](uint32_t key) { const auto it = index.find(key & ~1u); return it == index.end() || reach(f, analysis, key) != Reach::Here ? -1 : it->second; };
    const auto number = [&](uint32_t key) { const auto it = numbers.find(key); return it == numbers.end() ? -1 : it->second; };
    flow.nodes.resize(index.size());
    flow.live.resize(index.size());
    flow.entry = at(f.key);
    size_t n = 0;
    for (const auto& [pc, i] : f.code) {
        Node& node = flow.nodes[n++];
        const Transfer t = transfer(f, i, image);
        node.reads = uint8_t(condition_flags(i.cond) | flags_read(i));
        if (i.cond == kAlways) node.kills = both(flags_replaced(i));
        const auto jump = [&](uint32_t key) {
            if (const int32_t here = at(key); here >= 0) node.to.push_back(here);
            else if (const int32_t other = number(key); other >= 0 && node.callee < 0) { node.callee = other; node.tail = true; }
            else node.outside |= kAll;
        };
        switch (t.kind) {
            case Transfer::None: case Transfer::Stop: break;
            case Transfer::Return: node.outside |= kReturned; break;
            case Transfer::ExceptionReturn: node.outside |= kAll; break;
            case Transfer::Jump:
                if (t.target == kUnknown) node.outside |= kAll;
                else jump(t.target);
                if (!t.certain) node.outside |= kAll;
                break;
            case Transfer::Switch: for (const uint32_t key : *t.targets) jump(key); break;
            case Transfer::Call:
                if (!t.targets) node.back = at(t.back);
                else for (const uint32_t key : *t.targets) jump(key);
                if (t.certain) node.callee = number(t.target);
                if (node.callee < 0) node.outside |= kAll;
                break;
        }
        if (falls(i, t) && !(t.kind == Transfer::Call && i.cond == kAlways)) {
            node.next = at(i.end() | uint32_t(i.thumb));
            if (node.next < 0) jump(i.end() | uint32_t(i.thumb));
        }
    }
    return flow;
}

// What is read after a node, its own condition not counted.
uint8_t after(const Flow& flow, const Node& node, const std::vector<uint8_t>& starts) {
    uint8_t out = node.outside;
    if (node.next >= 0) out |= flow.live[size_t(node.next)];
    for (const int32_t t : node.to) out |= flow.live[size_t(t)];
    if (node.callee >= 0) {
        const uint8_t callee = starts[size_t(node.callee)];
        if (node.tail) out |= callee;
        else {
            const uint8_t later = node.back >= 0 ? flow.live[size_t(node.back)] : kAll;
            out |= uint8_t((callee & kAll) | (later & both(callee >> 4)));
        }
    }
    return out;
}
void solve(Flow& flow, const std::vector<uint8_t>& starts) {
    for (bool again = true; again;) {
        again = false;
        for (size_t n = flow.nodes.size(); n-- > 0;) {
            const Node& node = flow.nodes[n];
            const uint8_t before = uint8_t(node.reads | (after(flow, node, starts) & ~node.kills));
            if (before != flow.live[n]) { flow.live[n] = before; again = true; }
        }
    }
}

// Every aligned word of the program that is the key of one of its functions: a table, a literal, a virtual function. And what is computed from pc, or was found in a
// register before a jump.
std::unordered_set<uint32_t> keys_in_words(const Analysis& analysis, const Image& image, const Numbers& numbers) {
    std::unordered_set<uint32_t> found;
    const auto see = [&](uint32_t v) { if (numbers.count(v)) found.insert(v); };
    for (const Segment& s : image.program().segments)
        for (size_t at = size_t(-s.address & 3); at + 4 <= s.bytes.size(); at += 4) see(uint32_t(s.bytes[at] | s.bytes[at + 1] << 8 | s.bytes[at + 2] << 16) | uint32_t(s.bytes[at + 3]) << 24);
    for (const Pointer& p : image.program().pointers) see(uint32_t(p.target));
    if (image.program().entry != kNowhere) see(uint32_t(image.program().entry));
    for (const auto& [key, f] : analysis.functions) {
        for (const auto& [pc, i] : f.code) if (i.data() && i.target != kUnknown) { see(i.target); see(i.target | 1); }
        for (const auto& [pc, site] : f.sites) if (const auto i = f.code.find(pc); i != f.code.end() && !transfer(f, i->second, image).certain) see(site.target);
    }
    return found;
}

}  // namespace

ProgramFlags program_flags(const Analysis& analysis, const Image& image) {
    Numbers numbers;
    std::vector<uint32_t> keys;
    for (const auto& [key, f] : analysis.functions) { numbers.emplace(key, int32_t(keys.size())); keys.push_back(key); }
    std::vector<Flow> flows;
    flows.reserve(keys.size());
    for (const auto& [key, f] : analysis.functions) flows.push_back(flow_of(f, analysis, image, numbers));

    // From the callees to their callers: what a function reads and hands through.
    std::vector<std::vector<int32_t>> users(keys.size());
    for (size_t g = 0; g < flows.size(); ++g) for (const Node& node : flows[g].nodes) if (node.callee >= 0) users[size_t(node.callee)].push_back(int32_t(g));
    std::vector<uint8_t> starts(keys.size());
    std::vector<bool> waits(keys.size(), true);
    std::deque<int32_t> work;
    for (size_t g = keys.size(); g-- > 0;) work.push_back(int32_t(g));
    while (!work.empty()) {
        const size_t g = size_t(work.front());
        work.pop_front();
        waits[g] = false;
        solve(flows[g], starts);
        const uint8_t start = flows[g].entry >= 0 ? flows[g].live[size_t(flows[g].entry)] : kAll;
        if (start == starts[g]) continue;
        starts[g] = start;
        for (const int32_t user : users[g]) if (!waits[size_t(user)]) { waits[size_t(user)] = true; work.push_back(user); }
    }

    // A comparison that nothing in the function reads and that reaches a return. In ARM state an s is a decision too; Thumb has it on nearly everything.
    size_t g = 0;
    for (const auto& [key, f] : analysis.functions) {
        Flow& flow = flows[g++];
        size_t n = 0;
        for (const auto& [pc, i] : f.code) {
            const uint8_t out = after(flow, flow.nodes[n++], starts);
            const uint32_t written = flags_written(i);
            if (written && (i.compares() || !i.thumb) && !(out & written) && (out >> 4 & written)) flow.answers = true;
        }
    }

    // From the callers to their callees: what is read after a return.
    const std::unordered_set<uint32_t> in_words = keys_in_words(analysis, image, numbers);
    std::vector<uint8_t> returns(keys.size(), kAll);
    std::vector<bool> called(keys.size());
    for (size_t caller = 0; caller < flows.size(); ++caller) for (const Node& node : flows[caller].nodes) if (node.callee >= 0 && size_t(node.callee) != caller) called[size_t(node.callee)] = true;
    for (size_t f = 0; f < keys.size(); ++f) if (called[f] && !flows[f].answers && !in_words.count(keys[f])) returns[f] = 0;
    for (bool again = true; again;) {
        again = false;
        for (size_t caller = 0; caller < flows.size(); ++caller) {
            for (const Node& node : flows[caller].nodes) {
                if (node.callee < 0) continue;
                const uint8_t later = node.tail ? kReturned : node.back >= 0 ? flows[caller].live[size_t(node.back)] : kAll;
                const uint8_t read = uint8_t((later & kAll) | (later >> 4 & returns[caller]));
                uint8_t& of = returns[size_t(node.callee)];
                if (read & ~of) { of |= read; again = true; }
            }
        }
    }

    ProgramFlags out;
    for (size_t f = 0; f < keys.size(); ++f) out.functions[keys[f]] = {uint32_t(starts[f] & kAll), uint32_t(starts[f] >> 4), returns[f]};
    return out;
}

std::map<uint32_t, uint32_t> live_flags(const CodeFunction& function, const Analysis& analysis, const Image& image, const ProgramFlags& program) {
    // The functions that this one names, numbered as they come.
    Numbers numbers;
    std::vector<uint8_t> starts;
    const auto name = [&](uint32_t key) {
        const auto it = program.functions.find(key);
        if (it != program.functions.end() && numbers.emplace(key, int32_t(starts.size())).second) starts.push_back(uint8_t(it->second.reads | it->second.passes << 4));
    };
    for (const auto& [pc, i] : function.code) {
        const Transfer t = transfer(function, i, image);
        if (t.target != kUnknown) name(t.target);
        if (t.targets) for (const uint32_t key : *t.targets) name(key);
        name(i.end() | uint32_t(i.thumb));
    }
    Flow flow = flow_of(function, analysis, image, numbers);
    solve(flow, starts);
    const uint32_t returns = program.of(function.key).returns;
    std::map<uint32_t, uint32_t> live;
    size_t n = 0;
    for (const auto& [pc, i] : function.code) {
        const uint8_t out = after(flow, flow.nodes[n++], starts);
        live.emplace_hint(live.end(), pc, (out & kAll) | (out >> 4 & returns));
    }
    return live;
}

}  // namespace nue::legacy::arm::tool::a32
