#include "nue_legacy/x86/function_table.hpp"

#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/module.h"

namespace nue::legacy::x86 {

FunctionTable::FunctionTable() { entries_.resize(16); mask_ = 15; shift_ = 28; }

void FunctionTable::set(uint32_t address, X86Function* function, uint32_t kind, const char* name) {
    if (address == 0 || !function) throw GuestFault(address, "a function needs an address other than 0 and a body");
    if ((used_ + 1) * 2 > entries_.size()) grow();
    for (uint32_t at = address * 0x9E3779B1u >> shift_;; ++at) {
        Entry& e = entries_[at & mask_];
        if (e.address != address && (e.address || e.function)) continue;
        if (e.address == 0) ++used_;
        if (!e.function) ++count_;
        e = {function, name, address, kind};
        return;
    }
}

void FunctionTable::clear(uint32_t address) {
    if (Entry* e = const_cast<Entry*>(find(address))) { *e = {nullptr, nullptr, address, kFunctionPlain}; --count_; }
}

void FunctionTable::grow() {
    std::vector<Entry> old(entries_.size() * 2);
    old.swap(entries_);
    mask_ = uint32_t(entries_.size() - 1);
    --shift_;
    used_ = count_ = 0;
    for (const Entry& e : old) if (e.function) set(e.address, e.function, e.kind, e.name);
}

void x86_add_module(FunctionTable& table, const X86Module& module) {
    if (module.version != kX86CodeVersion) {
        throw GuestFault(module.entry, std::string(module.name) + " was recompiled for version " + std::to_string(module.version) + " of these headers, which are at " +
                                           std::to_string(kX86CodeVersion) + ": run nue_x86_recomp again");
    }
    for (uint32_t i = 0; i < module.function_count; ++i) table.set(module.functions[i].guest, module.functions[i].host, module.functions[i].kind);
}

}  // namespace nue::legacy::x86
