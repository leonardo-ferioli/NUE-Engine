// How much memory the title has, and which edition of the system it was written for: some answers depend on it.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system::memory {

// The program's, 0x05508001 for 5.50. The highest there is when no program is loaded or it does not say.
uint32_t sdk_version();

struct Limits {
    uint64_t direct = 0;                                                // sceKernelGetDirectMemorySize
    uint64_t flexible = 0;                                              // sceKernelConfiguredFlexibleMemorySize
};
// What the program's parameters ask for, or what the console gives when they say nothing. Asks the bridge about the program: without the lock of the books.
Limits limits();

}  // namespace nue::legacy::ps4::system::memory
