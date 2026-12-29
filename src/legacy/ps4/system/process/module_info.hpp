#pragma once
#include "nue_legacy/ps4/bridge/process.hpp"
#include "process/types.hpp"

#include <vector>

namespace nue::legacy::ps4::system::process {

// Whether the title sees the module: its program, what that needs, and what it has loaded since. The host program links the others beforehand, and they wait.
bool is_loaded(const Module& module);
const Module* loaded_module(int32_t handle);                                // null: no image, or one that the title has not loaded
// The module that has the address, in its code (`where` & 1), its data (& 2) or what is read-only since it was relocated (& 4).
const Module* loaded_module_at(uint64_t address, uint32_t where);

std::vector<SegmentInfo> segments_of(const Module& module);                 // the code, the data and the read-only data, in this order

// Handles of the title's modules and of the system's. False: nobody has that one. `bytes` is set too.
bool describe(int32_t handle, ModuleInfo& out);
bool describe(int32_t handle, ModuleInfoEx& out);

}  // namespace nue::legacy::ps4::system::process
