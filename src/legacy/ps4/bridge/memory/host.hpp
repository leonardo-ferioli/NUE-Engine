// What the window needs of the host. One file per way of doing it: host_windows.cpp (a section and placeholders), host_linux.cpp (a memory file; Android too), host_apple.cpp
// (memory entries), and host_region.cpp, which has only what nue/vm.h has and therefore no aliases.
#pragma once
#include "memory/pages.hpp"
#include "memory/ranges.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::memory {

// Every call comes with the window's lock, and with ranges in whole pages of the console inside the pieces that were added.
class HostMemory {
public:
    virtual ~HostMemory() = default;                                    // gives everything back
    virtual bool aliases() const = 0;
    virtual uint64_t grain() const = 0;                                 // a piece begins at a multiple of it
    virtual bool add_piece(uint64_t address, uint64_t size) = 0;        // these addresses and no others; false when somebody has them

    virtual bool commit(uint64_t address, uint64_t size, Access access) = 0;                       // zeros where there is nothing. False: there is nothing still
    virtual bool can_show(uint64_t, uint64_t, uint64_t) const { return true; }                     // address, size, offset: false when they are at another address already
    virtual bool map(uint64_t address, uint64_t size, uint64_t offset, Access access) = 0;         // physical memory over whatever is there. False: now there is nothing
    virtual bool protect(uint64_t address, uint64_t size, Access access) = 0;                      // where there is something
    virtual bool clear(uint64_t address, uint64_t size) = 0;            // whatever is there goes. False: the host refused, and it is all still there
    // Host pages cannot always go alone: what else is gone for a moment, and comes back, when these pages are cleared or mapped over.
    virtual Range disturbs(uint64_t first, uint64_t end) const { return {first, end}; }
};

// Memory that can be shown at several addresses. nullptr: this host cannot, and `why` says what is missing. `pages` are the window's, and `change` its lock: Windows needs both to
// put a view back as it was, and to let a thread wait that finds its page gone for that moment.
std::unique_ptr<HostMemory> make_shared_memory(uint64_t physical_bytes, const PageTable& pages, std::mutex& change, std::string* why);
std::unique_ptr<HostMemory> make_region_memory();

// The process's address space as it is now. Other threads change it at any time: what this says is where to try.
std::vector<Range> free_host_ranges(uint64_t from, uint64_t to);
struct HostSpace {
    uint64_t end = 0;                                                   // no address of the process is above it
    bool from_the_top = true;                                           // where the host puts what it is asked for without an address
};
HostSpace host_space();

}  // namespace nue::legacy::ps4::memory
