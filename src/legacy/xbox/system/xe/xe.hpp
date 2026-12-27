// The executable, and what a title can learn of the console it runs on.
//
//   sections.cpp   XeLoadSection, XeUnloadSection
//   identity.cpp   hardware, kernel version, keys, the name of the executable
//   launch.cpp     the page that one executable leaves for the next
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::xe {

// LAUNCH_DATA_PAGE. LaunchDataPage points at one that the title allocated, or at none.
struct LaunchDataPage {
    uint32_t Type, TitleId;                                 // Type 0: from a title, 1: to the dashboard, 2: from the dashboard, 3: from a debugger, a command line
    char Path[520];                                         // of the executable to start
    uint32_t Flags;
    uint8_t Unused[492], Data[3072];                        // Data: for the next executable
};
static_assert(sizeof(LaunchDataPage) == 4096 && offsetof(LaunchDataPage, Flags) == 528 && offsetof(LaunchDataPage, Data) == 1024);

void add_sections(Exports& e);
void add_identity(Kernel& k);
void add_launch(Kernel& k);

// Gives the page to the host program. The path in it; empty without a page.
std::string hand_over_launch_data(Kernel& k);

}  // namespace nue::legacy::xbox::system::xe
