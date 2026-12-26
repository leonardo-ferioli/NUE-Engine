// The user region as NtAllocateVirtualMemory and its family see it: reserved ranges, and in them pages that are committed. The pages themselves are Memory's.
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <cstdint>
#include <map>

namespace nue::legacy::xbox::system {

class Kernel;

enum : uint32_t { kMemCommit = 0x1000, kMemReserve = 0x2000, kMemDecommit = 0x4000, kMemRelease = 0x8000, kMemFree = 0x10000, kMemReset = 0x80000, kMemTopDown = 0x100000, kMemNoZero = 0x800000 };

struct MemoryInformation { uint32_t BaseAddress, AllocationBase, AllocationProtect, RegionSize, State, Protect, Type; };     // MEMORY_BASIC_INFORMATION

class VirtualMemory {
public:
    explicit VirtualMemory(Kernel& kernel) : kernel_(kernel) {}
    NtStatus allocate(uint32_t& base, uint32_t zero_bits, uint32_t& size, uint32_t type, uint32_t protection);
    NtStatus free(uint32_t& base, uint32_t& size, uint32_t type);
    NtStatus protect(uint32_t& base, uint32_t& size, uint32_t protection, uint32_t& old);
    NtStatus query(uint32_t address, MemoryInformation& out);

private:
    struct Range { uint32_t size, protection; };
    Kernel& kernel_;
    std::map<uint32_t, Range> ranges_;                              // reserved, by base
};

}  // namespace nue::legacy::xbox::system
