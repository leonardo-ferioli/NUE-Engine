// The program's functions in the table, and the host's in their place.
#include "guest_impl.hpp"
#include "nue_legacy/ppc/guest.hpp"

#include <algorithm>

namespace nue::legacy::dol::bridge {

// Calls that the recompiler made by name do not look into the table: a port names the addresses that it replaces in host_functions of its configuration (README.md).
void GuestImpl::replace(uint32_t address, ppc::PPCFunction750* function) {
    if (address & 3) {
        DOL_BRIDGE_LOG(NUE_LOG_ERROR, "no function begins at %08x: nothing is replaced", address);
        return;
    }
    if (function) replaced_[address] = function;
    else { replaced_.erase(address); function = own_function(address); }
    functions_.set(address, function ? ppc::ppc_any<ppc::PPCContext750>(function) : nullptr);
}

void GuestImpl::add_module(const ppc::PPCModule& module) {
    const char* const name = module.name ? module.name : "?";
    if (module.version != ppc::kPpcCodeVersion)
        ppc::fatal("dol_bridge: the code of %s was made by version %u of the recompiler, and this is %u", name, module.version, ppc::kPpcCodeVersion);
    if (module.cpu != ppc::Cpu::Gekko && module.cpu != ppc::Cpu::Broadway) ppc::fatal("dol_bridge: the code of %s was made for another processor", name);
    if (module.section_bases) ppc::fatal("dol_bridge: %s is a relocatable module, which the program links itself: add_relocatable", name);
    if (std::find(modules_.begin(), modules_.end(), &module) == modules_.end()) modules_.push_back(&module);
    ppc::ppc_add_module(functions_, module);
    for (const auto& [address, function] : replaced_) functions_.set(address, ppc::ppc_any<ppc::PPCContext750>(function));
}

ppc::PPCFunction750* GuestImpl::own_function(uint32_t address) const {
    for (size_t m = modules_.size(); m-- > 0;)
        for (uint32_t n = 0; n < modules_[m]->function_count; ++n)
            if (modules_[m]->functions[n].guest == address) return reinterpret_cast<ppc::PPCFunction750*>(modules_[m]->functions[n].host);
    return nullptr;
}

}  // namespace nue::legacy::dol::bridge
