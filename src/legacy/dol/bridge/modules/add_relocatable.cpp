// Nothing yet: package dol-threads puts its own code in this file's place. Until then the functions of a module that the program links are not found.
#include "guest_impl.hpp"

namespace nue::legacy::dol::bridge {

void GuestImpl::add_relocatable(const ppc::PPCModule& module, uint32_t id, std::span<const uint32_t>, uint32_t) {
    DOL_BRIDGE_LOG(NUE_LOG_ERROR, "module %u (%s) is not registered: this build of the bridge has no relocatable modules", id, module.name ? module.name : "?");
}

}  // namespace nue::legacy::dol::bridge
