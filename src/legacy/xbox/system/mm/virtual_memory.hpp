// The user region as NtAllocateVirtualMemory and its family see it: reserved ranges, and in them pages that are committed. The pages themselves are Memory's.
//
//   virtual_memory.cpp          reserve and commit
//   virtual_memory_search.cpp   where a range goes when the title names no address
//   virtual_memory_pages.cpp    free, protect, query
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <cstdint>
#include <map>

namespace nue::legacy::xbox::system {

class Kernel;

enum : uint32_t { kMemCommit = 0x1000, kMemReserve = 0x2000, kMemDecommit = 0x4000, kMemRelease = 0x8000, kMemFree = 0x10000, kMemReset = 0x80000, kMemTopDown = 0x100000, kMemNoZero = 0x800000 };
inline constexpr uint32_t kMemPrivate = 0x20000;                    // the type of whatever is reserved: this console has neither views nor image mappings
inline constexpr NtStatus kStatusNotCommitted = NtStatus(0xC000002D);

struct MemoryInformation { uint32_t BaseAddress, AllocationBase, AllocationProtect, RegionSize, State, Protect, Type; };     // MEMORY_BASIC_INFORMATION

// `base` and `size` go in as the title gave them and come out as what was done; with an error they stay as they were.
class VirtualMemory {
public:
    explicit VirtualMemory(Kernel& kernel) : kernel_(kernel) {}
    NtStatus allocate(uint32_t& base, uint32_t zero_bits, uint32_t& size, uint32_t type, uint32_t protection);
    NtStatus free(uint32_t& base, uint32_t& size, uint32_t type);
    NtStatus protect(uint32_t& base, uint32_t& size, uint32_t protection, uint32_t& old);
    NtStatus query(uint32_t address, MemoryInformation& out);
    uint32_t reserved_bytes();

private:
    struct Range { uint32_t size, protection; };                    // protection: as the title gave it when it reserved
    using Ranges = std::map<uint32_t, Range>;

    void adopt_image();                                             // the executable's range is reserved before the title runs; it may be loaded after the kernel is made
    Ranges::iterator holding(uint32_t address);                     // the range that has it, or end()
    bool is_free(uint32_t base, uint32_t size) const;
    uint32_t find_hole(uint32_t size, uint32_t highest, bool top_down) const;      // 0: none
    NtStatus commit(uint32_t base, uint32_t size, uint32_t protection);

    Kernel& kernel_;
    Ranges ranges_;                                                 // by base
    uint32_t hint_ = 0;                                             // where the next search begins
    bool has_image_ = false;
};

}  // namespace nue::legacy::xbox::system
