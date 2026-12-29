// How a title ends, for whoever ends it: libkernel here, and the system's own C library (libc/).
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

namespace nue::legacy::ps4::system::process {

// Runs `function` before the title ends, or when the module that `owner` lies in goes (finish_handlers), whichever is first: once.
void add_at_exit(uint64_t function, uint64_t argument, uint64_t owner);
// Those of one owner, last first; 0: all that are left.
void finish_handlers(X64Context& c, uint64_t owner);

[[noreturn]] void exit_with_handlers(X64Context& c, int32_t code);          // `exit`

}  // namespace nue::legacy::ps4::system::process
