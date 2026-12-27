// Owner: package ppc-passes. Each pass has a file of its own and is called from here, in the order they build on each other. README.md says what they do.
#include "passes/kept.hpp"
#include "passes/rewrite.hpp"
#include "passes/saves.hpp"

#include <cstdio>
#include <map>

namespace nue::legacy::ppc::tool {
namespace {
using namespace passes;

// The registers a function gives back: its saves and restores go where they can.
void give_back(Unit& unit, const Reader& reader, const Names& names, const Regs& wanted, std::vector<Body>& bodies, Texts& texts) {
    const std::map<uint32_t, Kept> found = find_kept(unit, wanted);
    for (Body& b : bodies) {
        const Kept& k = found.at(b.function->address);
        b.kept = k.given_back;
        if (b.in_context) continue;                                     // it saves and restores what is in the context, as the guest does
        b.kept = b.kept - k.saved;
        if (k.idle.empty() && k.helpers.empty()) continue;
        std::string& text = texts.at(b.function->address);
        std::string before = text;
        if (leave_saves_out(unit, *b.function, k, text)) {
            read_body(reader, names, b);
            if (!b.in_context) {
                b.kept |= k.idle_registers;
                b.saved = k.idle_registers;
                continue;
            }
        }
        text = std::move(before);
        read_body(reader, names, b);
    }
}

void say(const Unit& unit, const std::vector<Body>& bodies, const Flow& flow) {
    std::map<std::string, size_t> stay;
    size_t in_context = 0, saves = 0;
    for (const Body& b : bodies) {
        if (b.in_context) { ++in_context; ++stay[b.why]; }
        saves += size_t(b.saved.count());
    }
    std::printf("%s: registers in locals: %zu functions, %zu of them stay in the context, %zu registers of callers not saved\n", unit.program.name.c_str(), bodies.size(), in_context, saves);
    for (const auto& [why, count] : stay) std::printf("    in the context: %zu x %s\n", count, why.c_str());
    size_t shown = 0;
    for (const Body& b : bodies) {
        const Regs missing = (b.hard_in & flow.local) - flow.arguments;
        if (!b.taken || b.in_context || !missing.any() || ++shown > 8) continue;
        std::printf("    %s takes %s from its caller: a call through a pointer does not give it\n", b.function->name.c_str(), passes::names(*unit.cpu, missing).c_str());
    }
}
}  // namespace

void improve(Unit& unit, Texts& texts) {
    Flow flow;
    flow.local = chosen(unit);
    flow.link = unit.options.elide_return_lr;
    flow.abi = abi(*unit.cpu);
    if (!flow.local.any() && !flow.link) return;

    const Reader reader(*unit.cpu, flow.local | (flow.link ? one(kLr) : Regs{}));
    std::vector<Body> bodies(texts.size());
    Names names;
    size_t n = 0;
    for (const auto& [address, text] : texts) {
        Body& b = bodies[n];
        b.function = &unit.functions.at(address);
        b.text = &text;
        names.emplace(b.function->name, int32_t(n++));
    }
    for (Body& b : bodies) read_body(reader, names, b);
    if (const Regs theirs = flow.local & flow.abi.kept; theirs.any()) give_back(unit, reader, names, theirs, bodies, texts);
    const std::vector<bool> taken = find_taken(unit, bodies);
    for (size_t k = 0; k < bodies.size(); ++k) bodies[k].taken = taken[k];
    find_flow(bodies, flow);

    const Rewriter rewriter{unit, reader, bodies, flow};
    for (const Body& b : bodies) {
        if (b.in_context) continue;
        std::string text = rewriter.function(b);
        texts.at(b.function->address) = std::move(text);                // of this body only: the others look at what flow.cpp found, and not at the text
    }
    say(unit, bodies, flow);
}

}  // namespace nue::legacy::ppc::tool
