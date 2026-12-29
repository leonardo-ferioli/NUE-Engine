// Computed jumps: where `br xN` can go when its register was worked out from a table and an index. README.md has the forms.
//
// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt).
#pragma once
#include "a64/analyse/graph.hpp"
#include "a64/analyse/solve.hpp"

namespace nue::legacy::arm::tool::a64::find {

struct Unresolved {                                                     // a jump that is worked out, and nobody knows from what
    uint32_t at = 0;
    std::set<uint32_t> read;                                            // where its table led for as long as that made sense
    std::string value;                                                  // the expression, for whoever writes the options
};
struct Jumps {
    Targets targets;                                                    // the resolved ones; also outside the function
    std::vector<Unresolved> unresolved;
    std::set<uint32_t> unbounded;                                       // of `targets`: nothing before the jump says how long the table is, and the table does
    std::vector<Read> read;                                             // entries of the tables
};

// The function that begins at `start` and stays below `limit`. `told`: targets that others know, the options or a function that this one is part of. When it returns, `graph` is the
// walk with all targets that were found.
Jumps resolve_jumps(const Module& module, Graph& graph, uint32_t start, uint32_t limit, const std::set<uint32_t>& roots, const Targets& told, const std::vector<Pad>& pads, Pool& pool);

}  // namespace nue::legacy::arm::tool::a64::find
