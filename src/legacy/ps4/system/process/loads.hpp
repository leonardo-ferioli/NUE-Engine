// Modules at run time, for whoever loads them: sceKernelLoadStartModule and libSceSysmodule ask here.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

namespace nue::legacy::ps4::system::process {

// The handle of the module with this path or name, started if the title had not loaded it yet; `answer` (may be null) then gets what its start said. Or an errno with a minus:
// ENOENT when nobody has it (the log says what to recompile), EINVAL when its start refuses.
int32_t load_and_start(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, int32_t* answer);
// The opposite, as often as it was loaded; the last time it stops, and `answer` gets what its end said. 0 or an errno with a minus.
int32_t stop_and_unload(X64Context& c, int32_t handle, uint64_t arguments, uint64_t pointer, int32_t* answer);

int32_t loads_of(int32_t handle);                                           // how many times the title has loaded it by name

}  // namespace nue::legacy::ps4::system::process
