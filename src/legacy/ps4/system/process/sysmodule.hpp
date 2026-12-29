#pragma once
#include <cstdint>
#include <string>

namespace nue::legacy::ps4::system::process {

enum SystemModuleFlag : uint8_t {
    kFromTitle = 1,                                                         // the title brings it, in /app0/sce_module
    kForDevelopers = 2,                                                     // only consoles of developers load it; the others say yes and load nothing
};
struct SystemModuleId {
    uint32_t id;
    const char* name;                                                       // without its "libSce"
    uint8_t flags = 0;
    uint32_t last_sdk = ~0u;                                                // titles written for a later one get another module instead of it
};
const SystemModuleId* system_module_id(uint32_t id);                       // null: no such number
std::string file_name(const SystemModuleId& module);                       // "libSceFiber"

}  // namespace nue::legacy::ps4::system::process
