// Nothing yet: package ps3-process puts its own code in this file's place (../parts.hpp).
#include "parts.hpp"
#include "nue_legacy/ps3/system/modules.hpp"

namespace nue::legacy::ps3 {
void add_process(Runtime&, const SystemDesc&) {}
void add_module_file(std::string, const Executable*, const ppc::PPCModule*) {}
}  // namespace nue::legacy::ps3
