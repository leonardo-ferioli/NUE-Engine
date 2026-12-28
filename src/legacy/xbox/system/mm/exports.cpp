#include "mm/mm.hpp"

namespace nue::legacy::xbox::system {

void add_mm(Kernel& k) {
    Exports& e = k.bridge.exports();
    mm::add_virtual_memory(e);
    mm::add_contiguous(e);
    mm::add_system_memory(e);
    mm::add_physical(e);
    mm::add_pool(e);
    mm::add_statistics(e);
    mm::add_debug_kit(e);
    mm::add_kernel_image(k);
    // MmGlobalData (ex/internals.cpp) has a pointer to the number of free pages as its third word. From here on that number is right after every allocation.
    constexpr uint32_t kGlobalData = 102;
    if (e.provided(kGlobalData)) k.memory().show_free_pages(k.variable<uint32_t>(kGlobalData)[2]);
}

}  // namespace nue::legacy::xbox::system
