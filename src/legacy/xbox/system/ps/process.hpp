// The one process of the console, as every KThread names it, and the list of its threads.
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::ps {

inline constexpr int8_t kNormalPriority = 8;                // of the process, and so of a new thread

uint32_t process(Kernel& k);                                // the guest address of its KProcess
void add_threads(Kernel& k);
void add_process(Exports& e);

}  // namespace nue::legacy::xbox::system::ps
