// Leaving a function sideways, and which image an address belongs to (nue_legacy/x64/runtime.hpp, X64Resume in x64_context.h).
#include "nue_legacy/x64/runtime.hpp"

#include <mutex>
#include <vector>

namespace nue::legacy::x64 {
namespace {
struct Registered { const X64Module* module; uint64_t base, size; };
std::mutex g_mutex;
std::vector<Registered>& modules() { static auto* m = new std::vector<Registered>; return *m; }
}  // namespace

void register_module(const X64Module& module, uint64_t image_bytes) {
    std::lock_guard lock(g_mutex);
    for (Registered& r : modules())
        if (r.module == &module) { r.base = *module.image; r.size = image_bytes; return; }
    modules().push_back({&module, *module.image, image_bytes});
}

const X64Module* module_at(uint64_t address) {
    std::lock_guard lock(g_mutex);
    for (const Registered& r : modules())
        if (address - r.base < r.size) return r.module;
    return nullptr;
}

}  // namespace nue::legacy::x64

// The registers are already those of the frame that goes on. Going outwards, the first function that has places to enter at and whose entry rsp is not below this one
// takes it (recomp/emit_function.cpp). With none, it leaves the guest as an exception and whoever started the thread reports it.
void x64_nonlocal(X64Context& c, uint64_t target) { throw X64Resume{target, c.r[X64_RSP]}; }
