// What a title says to a debugger. A console that is sold has none.
//
//   print.cpp         DbgPrint, DbgPrompt
//   breakpoints.cpp   DbgBreakPoint and its kin
//   symbols.cpp       the names of the modules a debugger would load symbols for
//   exports.cpp       the two flags that say whether a debugger is there, and what a bug check leaves
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::dbg {

void add_print(Exports& e);
void add_breakpoints(Exports& e);
void add_symbols(Exports& e);

}  // namespace nue::legacy::xbox::system::dbg
