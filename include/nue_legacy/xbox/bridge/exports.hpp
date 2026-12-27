// The kernel's exports as the guest finds them: an address for each ordinal, and behind it a host function or a variable in guest memory. One that nobody provides has
// an address too; the title stops with its name when it calls it.
//
//   NtStatus NtSetEvent(X86Context& ctx, uint32_t event, Guest<int32_t> previous);
//   NUE_XBOX_EXPORT(exports, NtSetEvent);               // ordinal, convention and bytes of arguments come from the table; a signature that disagrees does not compile
#pragma once
#include "nue_legacy/x86/host_call.hpp"
#include "nue_legacy/xbox/loader/kernel_exports.hpp"
#include "nue_legacy/xbox/memory_map.hpp"

#include <string>
#include <vector>

namespace nue::legacy::xbox {

class Exports {
public:
    explicit Exports(x86::FunctionTable& functions) : functions_(functions), data_(loader::kMaxOrdinal + 1) {}

    void provide(uint32_t ordinal, x86::X86Function* function);
    void provide_data(uint32_t ordinal, uint32_t address) {
        if (data_[ordinal]) twice_.push_back(ordinal);
        data_[ordinal] = address;
    }
    bool provided(uint32_t ordinal) const;
    uint32_t address(uint32_t ordinal) const;                                                   // what goes in an import table
    // Exports that two parts of the kernel provided: a mistake, which a test looks for. provide() by a port that replaces a function does not count.
    const std::vector<uint32_t>& twice() const { return twice_; }
    // An address for a host function that the guest gets as a pointer (a routine for a DPC, a handler). `name` must outlive this object.
    uint32_t callback(x86::X86Function* function, const char* name);
    // What an address among these is, for messages: "KeSetEvent (ordinal 145)"; "" when it is none.
    std::string describe(uint32_t address) const;

    template <uint32_t Ordinal, auto Function> void add() {
        static_assert(Ordinal != 0, "the kernel has no export of this name");
        constexpr loader::KernelExport kExport = *loader::find_export(Ordinal);
        static_assert(kExport.kind != loader::ExportKind::Data, "a variable: provide_data()");
        static_assert(kExport.kind == loader::ExportKind::Cdecl || x86::argument_bytes<Function> == kExport.argument_bytes, "the arguments are not those of the kernel's function");
        constexpr x86::Convention kConvention = kExport.kind == loader::ExportKind::Fastcall ? x86::Convention::Fastcall : kExport.kind == loader::ExportKind::Cdecl ? x86::Convention::Cdecl
                                                                                                                                                                    : x86::Convention::Stdcall;
        if (provided(Ordinal)) twice_.push_back(Ordinal);
        provide(Ordinal, &x86::host_function<Function, kConvention>);
    }

private:
    x86::FunctionTable& functions_;
    std::vector<uint32_t> data_;
    std::vector<const char*> callbacks_;
    std::vector<uint32_t> twice_;
};

#define NUE_XBOX_EXPORT(exports, function) (exports).add<::nue::legacy::xbox::loader::ordinal_of(#function), &function>()

}  // namespace nue::legacy::xbox
