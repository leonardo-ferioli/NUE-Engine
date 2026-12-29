#pragma once
#include "exceptions/state.hpp"

#include "nue_legacy/ps4/bridge/abi.hpp"

namespace nue::legacy::ps4::system::exceptions {

struct Delivery {
    int32_t signal = 0;
    Handling handling;
    Arrival arrival;
    SignalSet blocked;                                                      // before the handler, for its context
    SignalStack stack;
    bool own_stack = false;                                                 // the handler runs on `stack`
};
// Calls the handler with the thread's registers in a ucontext on its stack, and takes them back from there: a handler may change them. Answers what the thread shall have blocked
// from now on.
SignalSet run_handler(X64Context& c, const Delivery& d);

}  // namespace nue::legacy::ps4::system::exceptions
