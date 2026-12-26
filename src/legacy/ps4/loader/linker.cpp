// Relocations (nue_legacy/ps4/loader/linker.hpp). Package ps4-loader writes it.
#include "nue_legacy/ps4/loader/linker.hpp"

namespace nue::legacy::ps4::loader {

bool relocate(const ModuleFile& module, const Placement&, const Resolver&, std::string& error) {
    error = module.path + ": relocations are not applied yet";
    return false;
}

}  // namespace nue::legacy::ps4::loader
