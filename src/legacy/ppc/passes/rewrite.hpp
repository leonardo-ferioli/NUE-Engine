// Writes a function with its registers in locals.
#pragma once
#include "passes/flow.hpp"

namespace nue::legacy::ppc::tool::passes {

struct Rewriter {
    const Unit& unit;
    const Reader& reader;
    const std::vector<Body>& bodies;
    const Flow& flow;

    // The new text of a function that does not stay in the context.
    std::string function(const Body& b) const;

private:
    struct Job { const Body& b; bool frame = false; std::string out; };
    std::string line(const Job& job, std::string_view text) const;       // with the names of the locals
    void run(Job& job, const Node& n) const;
    void leaving(Job& job, const Node& n) const;
    void unit_turns(Job& job, const Node& n) const;
};

}  // namespace nue::legacy::ppc::tool::passes
