// Nothing yet: package wiiu-memory puts its own code in this file's place (../parts.hpp).
#include "parts.hpp"

namespace nue::legacy::wiiu {
void add_memory(Runtime&, const SystemDesc&) {}
void preinit_memory(Runtime&) {}
void release_thread_data(uint32_t) {}
}  // namespace nue::legacy::wiiu
