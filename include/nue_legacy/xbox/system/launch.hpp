// A title that is more than one executable. On the console it writes the path of the next one into a page of memory and restarts; the kernel then loads that one to the same address.
// Here the run ends, and the host program starts the next one in a Bridge and a System of its own, because each executable has its own recompiled code:
//
//   SystemConfig config = ...;                                                     // of the first one
//   NextTitle title{config.executable, config.disc + config.executable};
//   std::string launch;
//   config.on_exit = [&](uint32_t, const std::string& path) { launch = path; };
//   config.on_launch_data = [&](std::span<const uint8_t> page) { config.launch_data.assign(page.begin(), page.end()); };
//   for (bool again = true; again;) {
//       launch.clear();
//       config.executable = title.executable;
//       Bridge bridge({...});
//       System kernel(bridge, config);                                             // its own copy of the configuration
//       ... the chips, attached to this bridge; the renderer, the pads and the network can be the same as before ...
//       bridge.load(bytes_of(title.file), module_of(title.executable));            // the host program knows which X86Module it has for which file
//       bridge.run();
//       again = !launch.empty() && next_title(config, launch, title);
//   }
//
// What does not live on: memory that the title asked to keep (MmPersistContiguousMemory) and the picture on the display (AvSetSavedDataAddress), so the next one finds no address there.
#pragma once
#include "nue_legacy/xbox/system/system.hpp"

#include <string>
#include <string_view>

namespace nue::legacy::xbox::system {

struct NextTitle {
    std::string executable;                                 // for SystemConfig::executable
    std::string file;                                       // its path in NUE's virtual file system
};

// `launch` as on_exit gets it: `\Device\CdRom0;level2.xbe`, `\Device\Harddisk0\Partition1\TDATA\4e550001;extra\level3.xbe`. What stands before the ';' was to become D:.
// False: it names a device that a port does not have (a memory unit), or no file.
bool next_title(const SystemConfig& config, std::string_view launch, NextTitle& next);

}  // namespace nue::legacy::xbox::system
