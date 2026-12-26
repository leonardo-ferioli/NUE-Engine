// Reading an executable (nue_legacy/ps4/loader/module_file.hpp). Package ps4-loader writes it; until then every file is refused.
#include "nue_legacy/ps4/loader/module_file.hpp"

namespace nue::legacy::ps4::loader {

bool parse_module(std::span<const uint8_t>, const char* path, ModuleFile&, std::string& error) {
    error = std::string(path ? path : "") + ": executables are not read yet";
    return false;
}
uint64_t file_position(std::span<const uint8_t>, uint64_t) { return ~0ull; }
bool copy_image(std::span<const uint8_t>, const ModuleFile&, uint64_t) { return false; }

}  // namespace nue::legacy::ps4::loader
