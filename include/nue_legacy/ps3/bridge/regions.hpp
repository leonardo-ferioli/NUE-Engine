// The address space of a process in the kernel's terms: areas of 256 MiB, blocks of 64 KiB or 1 MiB, thread stacks with a hole below them.
#pragma once
#include "nue_legacy/guest_memory.hpp"

#include <memory>

namespace nue::legacy::ps3 {

enum : uint32_t { kUserBegin = 0x20000000, kUserEnd = 0xC0000000, kVideoMemory = 0xC0000000, kStacks = 0xD0000000, kSpu = 0xE0000000, kLayer = 0xDE000000 /* 32 MiB of the layer's own, at the end of the stacks */ };

class Regions {
public:
    static std::unique_ptr<Regions> create(ArenaMemory& arena);
    virtual ~Regions() = default;
    virtual uint32_t reserve(uint32_t bytes, uint32_t align, uint32_t at = 0) = 0;           // addresses without memory, in units of 256 MiB. 0: no room
    virtual void release(uint32_t address) = 0;
    virtual uint32_t allocate(uint32_t bytes, uint32_t page) = 0;                            // memory anywhere in the user range; page 0x10000 or 0x100000
    virtual bool map(uint32_t address, uint32_t bytes) = 0;                                  // memory inside a reserved range
    virtual bool unmap(uint32_t address, uint32_t bytes) = 0;
    virtual bool free(uint32_t address) = 0;
    virtual uint32_t size_of(uint32_t address) const = 0;                                    // of the block or mapping that starts there; 0: none does
    virtual uint32_t stack(uint32_t bytes) = 0;                                              // the lowest address of a new thread's stack
    virtual void free_stack(uint32_t address) = 0;
    virtual uint32_t find_user_area() = 0;                                                   // a free 256 MiB area, reserved
};

}  // namespace nue::legacy::ps3
