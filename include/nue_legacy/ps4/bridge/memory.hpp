// The part of the host's address space where a PlayStation 4 title lives. Everything a title can hold a pointer to that it may give to the GPU has to be below 1 TiB,
// because the GPU's descriptors have 40 bits for an address; and a title may ask for memory at an address it chooses. So one window is reserved at the start and every
// mapping of the title, its images and its stacks come out of it.
//
// This is address space and pages only. What sceKernelMapDirectMemory and the rest mean (physical ranges, types, names, queries) is the system layer's
// (src/legacy/ps4/system/memory), which keeps its own list and calls this.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace nue::legacy::ps4 {

inline constexpr uint64_t kPage = 0x4000;                               // the console's page; every size and address here is a multiple of it
inline constexpr uint64_t kGpuAddressLimit = 1ull << 40;

enum Protection : uint32_t { kCpuRead = 0x01, kCpuWrite = 0x02, kCpuExecute = 0x04, kGpuRead = 0x10, kGpuWrite = 0x20 };       // the numbers the title uses

struct SpaceConfig {
    // Where the window is. 0: the console's own addresses if this host has them free (then titles that insist on fixed addresses work), else wherever there is room
    // below the limit. A host with little address space (iOS, Android with 39 bits) gives a size it can have.
    uint64_t base = 0, size = 0;
    uint64_t physical_bytes = 5248ull << 20;                            // "direct memory" of a base console
};
struct Space {
    uint64_t base = 0, size = 0;                                        // the window
    bool console_addresses = false;                                     // fixed addresses of the console's user area can be given
    bool aliases = false;                                               // map_physical can show the same bytes at two addresses
};
bool create_space(const SpaceConfig& config, std::string* error);       // once; whoever needs memory first creates it with the defaults. False: no room, `error` says
const Space& space();                                                   // size 0: not created yet

// Address space. `hint`: the first free place at or after it (0: anywhere); with `exact` only there. 0 when there is none. A range is given back whole or in parts.
uint64_t reserve_range(uint64_t hint, uint64_t size, uint64_t alignment, bool exact);
void release_range(uint64_t address, uint64_t size);                    // its pages go too
bool range_is_free(uint64_t address, uint64_t size);

// Pages inside a reserved range. Committed pages are zero the first time. Protections: the CPU's bits count, the GPU's are for the caller's own books; the host's pages
// may be larger or smaller than the console's, and a host page has the most permissive protection of what is in it.
bool commit_pages(uint64_t address, uint64_t size, uint32_t protection);
bool protect_pages(uint64_t address, uint64_t size, uint32_t protection);
bool decommit_pages(uint64_t address, uint64_t size);

// Physical memory: `offset` bytes into the console's direct memory, shown at `address`. The same bytes may be shown at several addresses where the host can do it
// (Space::aliases); elsewhere a second mapping of a range that is mapped already fails. unmap_physical leaves the bytes for whoever maps them next.
bool map_physical(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection);
bool unmap_physical(uint64_t address, uint64_t size);

// For whoever reads the title's memory from outside its code, such as the renderer. Calls `use` and returns true; until `use` ends, a call that would make these bytes
// unreadable waits. False, without a call, when some of them are not readable now. `use` can hold more memory, must not run the title's code, and must not wait for a
// thread that may be giving back what is held.
bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use);

}  // namespace nue::legacy::ps4
