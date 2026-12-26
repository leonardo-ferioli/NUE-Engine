// The guest's 4 GiB: the image and what the game allocates below 0x80000000, RAM in one piece at 0x80000000, the kernel's own data at 0xD0000000 (memory_map.hpp).
// This class deals in pages; the rules of the kernel's memory functions are the system module's.
//
// Every page of the user region takes a page of RAM, as on the console: a game that uses up its 64 MiB is told so, and each page has a physical address that chips can
// be given. Pages are 4 KiB on every host; protections are kept, not enforced.
// Not thread safe: the processor's thread calls it. physical() may be read from any thread.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/xbox/device.hpp"

#include <memory>
#include <vector>

namespace nue::legacy::xbox {

class Memory {
public:
    static std::unique_ptr<Memory> create(uint32_t ram_bytes, std::string* error = nullptr);

    uint8_t* base() const { return base_; }                                                     // host address of guest address 0
    PhysicalMemory& physical() { return physical_; }
    uint32_t ram_bytes() const { return physical_.size(); }
    // A pointer the guest gave: any of the views of RAM. Not checked: mapped() is for that.
    template <class T = uint8_t> T* ptr(uint32_t address) const {
        if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
        return reinterpret_cast<T*>(base_ + address);
    }

    // ---- pages of the user region. Addresses and sizes are multiples of 4 KiB; protections are the PAGE_* values of guest_memory.hpp
    bool map(uint32_t address, uint32_t bytes, uint32_t protection = kPageReadWrite);          // zeroed. False: no RAM left, or a page is taken
    void unmap(uint32_t address, uint32_t bytes);                                               // pages that are not mapped are left alone
    bool mapped(uint32_t address, uint32_t bytes = 1) const;                                    // every byte, in any region
    uint32_t protection(uint32_t address) const;                                                // 0: not mapped
    void protect(uint32_t address, uint32_t bytes, uint32_t protection);

    // ---- RAM in one piece, from the top down as the console gives it. A guest address in 0x80000000...; 0: none
    uint32_t allocate_contiguous(uint32_t bytes, uint32_t lowest = 0, uint32_t highest = 0xFFFFFFFF, uint32_t alignment = kPage, uint32_t protection = kPageReadWrite);
    void free_contiguous(uint32_t address);
    uint32_t contiguous_size(uint32_t address) const;                                           // of the allocation that begins there; 0: none

    // ---- the kernel's data: pool, objects, stacks. Zeroed, 16-byte aligned. 0: none
    uint32_t allocate_system(uint32_t bytes, uint32_t alignment = 16) { return arena_->alloc(bytes, alignment); }
    void free_system(uint32_t address) { arena_->free(address); }

    uint32_t physical_address(uint32_t address) const;                                          // 0xFFFFFFFF: not in RAM
    uint32_t free_pages() const { return free_pages_; }

private:
    enum class Use : uint8_t { Free, User, Contiguous };
    struct Page { Use use = Use::Free; uint32_t protection = 0; uint32_t size = 0; };           // size: of a contiguous allocation, at its first page
    Memory() = default;

    std::unique_ptr<ArenaMemory> arena_;
    uint8_t* base_ = nullptr;
    PhysicalMemory physical_;
    std::vector<Page> ram_;                                                                     // by physical page
    std::vector<uint32_t> user_;                                                                // by page of the user region: physical page + 1
    uint32_t free_pages_ = 0;
};

}  // namespace nue::legacy::xbox
