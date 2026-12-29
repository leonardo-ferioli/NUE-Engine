// The window of this process (memory.hpp). Whoever needs memory first makes it with the defaults.
#include "memory/window.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4 {
namespace {

memory::Window& window() { static auto* w = new memory::Window; return *w; }        // never destroyed: threads of the title may still run when the process ends
memory::Window& ready() {
    memory::Window& w = window();
    static const bool made = [&] {
        std::string error;
        if (w.create({}, &error)) return true;
        NUE_LOGE("ps4", "%s", error.c_str());
        return false;
    }();
    (void)made;
    return w;
}

}  // namespace

bool create_space(const SpaceConfig& config, std::string* error) { return window().create(config, error); }
const Space& space() { return window().space(); }
std::vector<AddressRange> missing_addresses() { return window().missing(); }

uint64_t reserve_range(uint64_t hint, uint64_t size, uint64_t alignment, bool exact) { return ready().reserve(hint, size, alignment, exact); }
void release_range(uint64_t address, uint64_t size) { window().release(address, size); }
bool range_is_free(uint64_t address, uint64_t size) { return ready().is_free(address, size); }

bool commit_pages(uint64_t address, uint64_t size, uint32_t protection) { return window().commit(address, size, protection); }
bool protect_pages(uint64_t address, uint64_t size, uint32_t protection) { return window().protect(address, size, protection); }
bool decommit_pages(uint64_t address, uint64_t size) { return window().decommit(address, size); }
bool map_physical(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection) { return window().map(address, size, offset, protection); }
bool unmap_physical(uint64_t address, uint64_t size) { return window().unmap(address, size); }

bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use) { return window().hold(memory, bytes, use); }

}  // namespace nue::legacy::ps4
