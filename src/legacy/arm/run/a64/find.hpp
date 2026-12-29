// What the parts of the run time ask the A64Code of a context.
#pragma once
#include "nue_legacy/arm/a64/module.hpp"

namespace nue::legacy::arm::a64_run {

inline const A64Code* code_of(const A64Context& c) { return static_cast<const A64Code*>(c.code); }
A64Function find_in_code(A64Context& c, uint64_t target);                   // A64Host::find of a console that has nothing to add
std::string where(const A64Context& c, uint64_t address);                   // A64Code::describe, also for a context without one

}  // namespace nue::legacy::arm::a64_run
