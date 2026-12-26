// What a C++/CX program calls first: its runtime, its arguments, its memory, and the factories of the classes it uses.
#include "crt/crt.hpp"
#include "kernel/kernel.hpp"
#include "winrt/platform.hpp"

#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
HResult initialize(int32_t) { return S_Ok; }                    // the argument chooses the apartment, and there is only one
void uninitialize(int32_t) {}
char16_t** arguments(int32_t* count) {
    static const auto* all = [] {
        auto* a = new std::pair<std::vector<std::u16string>, std::vector<char16_t*>>;
        for (const std::string& w : crt::argument_words()) a->first.push_back(kernel::utf16(w.data(), w.size()));
        for (auto& w : a->first) a->second.push_back(w.data());
        a->second.push_back(nullptr);
        return a;
    }();
    if (count) *count = int32_t(all->first.size());
    return const_cast<char16_t**>(all->second.data());
}
void* allocate(X64Context& c, uint64_t bytes) { void* p = crt::allocate(bytes); if (!p) raise(c, E_OutOfMemory); return std::memset(p, 0, bytes); }      // compiled classes count on it
void deallocate(void* p) { if (p) crt::release(p); }
HResult factory_by_name(X64Context& c, const char16_t* name, const Guid* iid, void** out) {
    void* made = nullptr;
    const HResult r = get_activation_factory(c, name, *iid, &made);
    if (r >= 0) *out = made;                                    // untouched when there is none
    return r;
}
HResult copy_iids(int32_t count, uint32_t* out_count, const Guid* from, Guid** out) {
    const HResult r = give_iids(from, uint32_t(count < 0 ? 0 : count), out_count, out);
    return r;
}
void fail_fast() { fatal("xone: the title stopped itself (__abi_FailFast)"); }
const Export kExports[] = {
    NUE_VCC_AS("?InitializeData@Details@Platform@@YAJH@Z", initialize, Done, "always the free-threaded apartment"), NUE_VCC("?UninitializeData@Details@Platform@@YAXH@Z", uninitialize),
    NUE_VCC_AS("?GetCmdArguments@Details@Platform@@YAPEAPEA_WPEAH@Z", arguments, Done, "SystemConfig::command_line"), NUE_VCC("?Allocate@Heap@Details@Platform@@SAPEAX_K@Z", allocate), NUE_VCC("?Free@Heap@Details@Platform@@SAXPEAX@Z", deallocate),
    NUE_VCC_AS("?GetActivationFactoryByPCWSTR@@YAJPEAXAEAVGuid@Platform@@PEAPEAX@Z", factory_by_name, Done, "the classes of the layer (add_runtime_class) and of the title's libraries"),
    NUE_VCC("?GetIidsFn@@YAJHPEAKPEBU__s_GUID@@PEAPEAVGuid@Platform@@@Z", copy_iids), NUE_VCC("?__abi_FailFast@@YAXXZ", fail_fast),
};
}  // namespace
void add_startup() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
void add_exports() { add_startup(); add_exceptions(); add_types(); add_values(); add_events(); add_references(); add_numbers(); }
}  // namespace nue::legacy::xone::platform
