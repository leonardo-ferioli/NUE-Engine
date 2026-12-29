// How the end of a title's last thread reaches process/, which ends the title then.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

namespace nue::legacy::ps4::threads {

// `gone` runs on the last of the threads that start_thread started, after its guest code and before its `ended`, while it is still a whole thread. It may run again: it can
// start others. Null: nobody asks.
void on_last_thread(void (*gone)(X64Context& c));

}  // namespace nue::legacy::ps4::threads
