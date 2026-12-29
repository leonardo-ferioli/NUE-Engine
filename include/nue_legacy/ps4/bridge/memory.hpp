// The part of the host's address space where a PlayStation 4 title lives. Everything a title can hold a pointer to that it may give to the GPU has to be below 1 TiB,
// because the GPU's descriptors have 40 bits for an address; and a title may ask for memory at an address it chooses. So a window is reserved at the start, at the
// console's own addresses where the host has them free, and every mapping of the title, its images and its stacks come out of it.
//
// This is address space and pages only. What sceKernelMapDirectMemory and the rest mean (physical ranges, types, names, queries) is the system layer's
// (src/legacy/ps4/system/memory), which keeps its own list and calls this. How it is done on each host: src/legacy/ps4/bridge/memory/README.md.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::ps4 {

inline constexpr uint64_t kPage = 0x4000;                               // the console's page; every size and address here is a multiple of it
inline constexpr uint64_t kGpuAddressLimit = 1ull << 40;
inline constexpr uint64_t kUserArea = 0x1000000000ull, kUserAreaEnd = 0xFC00000000ull;      // where a title may map at addresses it chooses

enum Protection : uint32_t { kCpuRead = 0x01, kCpuWrite = 0x02, kCpuExecute = 0x04, kGpuRead = 0x10, kGpuWrite = 0x20 };       // the numbers the title uses

struct SpaceConfig {
    // Where the window is. Both 0: everything the host has free in the console's user area and between it and 0x2'0000'0000, where the console puts what a title maps
    // without an address; on a host with little address space (iOS, Android with 39 bits) the largest free range, less some room for the process itself.
    // Only `size`: one range of that size wherever there is one below the limit. Only `base`: from there to the first address that is taken. Both: exactly that.
    uint64_t base = 0, size = 0;
    uint64_t physical_bytes = 5248ull << 20;                            // "direct memory" of a base console. Costs nothing until it is mapped
    bool aliases = true;                                                // false: do not try to show physical memory twice, only what nue/vm.h can do
};
struct Space {
    uint64_t base = 0, size = 0;                                        // the largest piece of the window: hosts have things of their own among the console's addresses
    bool console_addresses = false;                                     // any fixed address of the console's user area can be given. False: missing_addresses() cannot
    bool aliases = false;                                               // map_physical can show the same bytes at two addresses
    uint64_t physical_bytes = 0;
};
struct AddressRange { uint64_t address = 0, size = 0; };
bool create_space(const SpaceConfig& config, std::string* error);       // once; whoever needs memory first creates it with the defaults. False: no room, `error` says
const Space& space();                                                   // size 0: not created yet
std::vector<AddressRange> missing_addresses();                          // the parts of the console's user area that the host had taken when the window was made

// Address space. `hint`: the first free place at or after it (0: anywhere); with `exact` only there, and then the host is also asked for addresses the window does not have,
// such as the 0x400000 of a program that is linked there. 0 when there is none: whoever asked says what the title wanted. A range is given back whole or in parts.
uint64_t reserve_range(uint64_t hint, uint64_t size, uint64_t alignment, bool exact);
void release_range(uint64_t address, uint64_t size);                    // its pages go too
bool range_is_free(uint64_t address, uint64_t size);                    // reserve_range would give exactly this one

// Pages inside a reserved range. Committed pages are zero the first time; to commit what is there already, private or physical, only changes its protection. Protections: the
// CPU's bits count, the GPU's give the same access to the host, and execution is no more than reading: no code of the title is ever run. False: nothing has changed.
bool commit_pages(uint64_t address, uint64_t size, uint32_t protection);
bool protect_pages(uint64_t address, uint64_t size, uint32_t protection);        // of pages that are all there
bool decommit_pages(uint64_t address, uint64_t size);                   // whatever is there goes: private pages for good, physical memory only from these addresses

// Physical memory: `offset` bytes into the console's direct memory, shown at `address` in a reserved range. What was at these addresses goes. The same bytes may be shown at
// several addresses where the host can do it (Space::aliases); elsewhere a second mapping of a range that is mapped already fails. unmap_physical is for pages that are all
// physical memory, whole mappings or parts of them; it leaves the bytes for whoever maps them next.
bool map_physical(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection);
bool unmap_physical(uint64_t address, uint64_t size);

// For whoever reads the title's memory from outside its code, such as the renderer. Calls `use` and returns true; until `use` ends, a call that would make these bytes
// unreadable waits, and only such a call. False, without a call, when some of them are not readable now. Memory outside the window is the host's: it is there. `use` can hold
// more memory, must not run the title's code, and must not wait for a thread that may be giving back what is held. It takes no lock, unless something near these bytes is changing.
bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use);

}  // namespace nue::legacy::ps4
