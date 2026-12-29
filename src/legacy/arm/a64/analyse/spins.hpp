// Loops that only another thread can end: they read memory, compare, and read it again. The generated code lets that thread run.
#pragma once
#include "a64/analyse/graph.hpp"

namespace nue::legacy::arm::tool::a64::find {

// The branches back that close one.
std::set<uint32_t> spins_of(const Code& code, const Graph& graph);

}  // namespace nue::legacy::arm::tool::a64::find
