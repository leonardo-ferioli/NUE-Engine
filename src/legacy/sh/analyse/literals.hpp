// Literals that change: the program stores to a word of a pool, and a load of it has to read memory. Boot code patches its exception stubs like that before it copies them, and hand-written code keeps counters there.
#pragma once

#include "analyse/seeds.hpp"

namespace nue::legacy::sh::recomp::discovery {

// Fills Analysis::changing_literals: what the configuration names, every literal that a store with a known address reaches, and the same words where the program copies their code to.
void find_changing_literals(const Discovery& d, Analysis* out);

// The value of this literal is in the generated code (emit/unit.cpp decides the same way).
bool taken_as_constant(const Discovery& d, const Analysis& analysis, uint32_t section, uint32_t address, const Literal& literal);

}  // namespace nue::legacy::sh::recomp::discovery
