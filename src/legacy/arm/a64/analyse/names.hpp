// Functions that are known by their names: a module's own symbols, or the names of its imports.
#pragma once
#include <string_view>

namespace nue::legacy::arm::tool::a64::find {

bool never_returns(std::string_view name);          // abort, exit, longjmp, what throws
bool returns_twice(std::string_view name);          // setjmp and its relatives

}  // namespace nue::legacy::arm::tool::a64::find
