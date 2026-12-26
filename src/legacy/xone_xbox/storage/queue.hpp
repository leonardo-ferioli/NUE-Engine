// The work on the saves, one after the other in the order the title asks for it, away from its threads. Each ends its operation on yet another thread, so a handler
// that waits for the next operation does not stop it.
#pragma once
#include "storage/store.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::storage {

struct Outcome { HResult code; Async::Result result; };
HResult start(AsyncKind kind, std::function<Outcome(Store&)> work, void** out);
HResult code_of(Result r);

}  // namespace nue::legacy::xone::xbox::storage
