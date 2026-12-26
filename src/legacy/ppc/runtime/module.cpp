#include "nue_legacy/ppc/guest.hpp"
#include "nue_legacy/ppc/module.h"

namespace nue::legacy::ppc {
namespace {
uint32_t place_of(const PPCModule& m, const PPCFuncMapping& f) {
    if (f.section == kPpcAbsolute) return f.guest;
    return m.section_bases && f.section < m.section_count && m.section_bases[f.section] ? m.section_bases[f.section] + f.guest : 0;
}
}  // namespace

void ppc_add_module(PPCFunctionTable& table, const PPCModule& module) {
    if (module.version != kPpcCodeVersion) fatal("ppc: %s was recompiled for version %u of this module, which is at %u: run nue_ppc_recomp again", module.name, module.version, kPpcCodeVersion);
    for (uint32_t i = 0; i < module.function_count; ++i)
        if (const uint32_t address = place_of(module, module.functions[i])) table.set(address, module.functions[i].host);
}

void ppc_remove_module(PPCFunctionTable& table, const PPCModule& module) {
    for (uint32_t i = 0; i < module.function_count; ++i)
        if (const uint32_t address = place_of(module, module.functions[i])) table.clear(address);
}

nue_result place(GuestMemory& memory, const Program& program) {
    if (program.relocatable) return NUE_ERR_INVALID_ARGUMENT;
    for (const Section& s : program.sections) {
        if (s.size == 0) continue;
        if (uint64_t(s.address) + s.size > 1ull << 32 || s.bytes.size() > s.size) return NUE_ERR_INVALID_ARGUMENT;
        for (uint64_t page = s.address & ~4095u, end = uint64_t(s.address) + s.size; page < end; page += 4096)
            if (memory.protection(uint32_t(page)) == 0)
                if (const nue_result r = memory.commit(uint32_t(page), 4096, kPageReadWrite); NUE_FAILED(r)) return r;
        uint8_t* p = memory.host(s.address, s.size);
        if (!p) return NUE_ERR_INVALID_ARGUMENT;
        if (!s.bytes.empty()) std::memcpy(p, s.bytes.data(), s.bytes.size());
        std::memset(p + s.bytes.size(), 0, s.size - s.bytes.size());
    }
    return NUE_OK;
}

}  // namespace nue::legacy::ppc
