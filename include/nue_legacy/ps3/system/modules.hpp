// The PRX files that a game loads by path (sys_prx_load_module, 480): the port gives each with its recompiled code before the program runs. Owner: package ps3-process.
#pragma once
#include "nue_legacy/ps3/bridge/runtime.hpp"

#include <string>

namespace nue::legacy::ps3 {

// `path` as the game names it: "/dev_bdvd/PS3_GAME/USRDIR/lib/some.prx"; case does not count. Both objects outlive the process.
void add_module_file(std::string path, const Executable* executable, const ppc::PPCModule* code);

}  // namespace nue::legacy::ps3
