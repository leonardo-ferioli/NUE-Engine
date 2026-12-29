// Destructors of the title's thread-local objects, seen from the module they belong to. The C library of the title keeps the list; libkernel counts how many
// each module still has to run, and asks the library before a module goes. For whoever unloads modules (process/, sceKernelStopUnloadModule).
#pragma once
#include "nue_legacy/ps4/bridge/process.hpp"

namespace nue::legacy::ps4::system {

// False: threads that live still have destructors of this module to run, and the C library does not say that they are the caller's own. It may call the guest.
bool may_unload(X64Context& c, const Module& module);

}  // namespace nue::legacy::ps4::system
