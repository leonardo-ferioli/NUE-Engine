#include "nue_legacy/xbox/bridge/exports.hpp"

namespace nue::legacy::xbox {

void Exports::provide(uint32_t ordinal, x86::X86Function* function) {
    const loader::KernelExport* e = loader::find_export(ordinal);
    functions_.set(kExportFunctions + 16 * ordinal, function, x86::kFunctionPlain, e ? e->name.data() : "?");
}
bool Exports::provided(uint32_t ordinal) const { return (ordinal < data_.size() && data_[ordinal]) || functions_.find(kExportFunctions + 16 * ordinal); }
uint32_t Exports::address(uint32_t ordinal) const { return ordinal < data_.size() && data_[ordinal] ? data_[ordinal] : kExportFunctions + 16 * ordinal; }

uint32_t Exports::callback(x86::X86Function* function, const char* name) {
    const uint32_t address = kHostFunctions + 16 * uint32_t(callbacks_.size());
    callbacks_.push_back(name);
    functions_.set(address, function, x86::kFunctionPlain, name);
    return address;
}

std::string Exports::describe(uint32_t address) const {
    if (address >= kHostFunctions && (address - kHostFunctions) / 16 < callbacks_.size()) return callbacks_[(address - kHostFunctions) / 16];
    if (address < kExportFunctions || address >= kHostFunctions) return {};
    const uint32_t ordinal = (address - kExportFunctions) / 16;
    const loader::KernelExport* e = loader::find_export(ordinal);
    return (e ? std::string(e->name) : std::string("kernel export")) + " (ordinal " + std::to_string(ordinal) + ")";
}

}  // namespace nue::legacy::xbox
