// The guest's 4 GiB: the image and what the game allocates below 0x80000000, RAM in one piece at 0x80000000, the kernel's own data at 0xD0000000 (memory_map.hpp).
// This class deals in pages; the rules of the kernel's memory functions are the system module's (system/mm).
//
// There is one count of RAM, as on the console: every page that is in use anywhere, by the game, the pool, a stack or an object of the kernel, takes one of the 16384
// pages of 4 KiB, and has a physical address that chips can be given. A game that uses up its 64 MiB is told so. A page of the user or the system region lies at its own
// place in the host; the part of the window at 0x80000000 that has its number shows other bytes, and only chips (physical()) and physical_address() know which are meant.
// Pages are 4 KiB on every host; protections are kept, not enforced.
//
// Not thread safe: the processor's thread calls it. physical() may be read from any thread.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/xbox/device.hpp"

#include <array>
#include <map>
#include <memory>
#include <vector>

namespace nue::legacy::xbox {

// Next to the PAGE_* values of guest_memory.hpp
inline constexpr uint32_t kPageNoCache = 0x200, kPageWriteCombine = 0x400;
// The first page of the kernel's image is there and can be read: engines look for the header of an executable at this place (system/mm fills it).
inline constexpr uint32_t kKernelImage = 0x80010000;

enum class PageUse : uint8_t {
    Free,
    Kernel,                                                 // never given out: page 0, the kernel's image, the graphics chip's instance memory, the page database
    Contiguous,
    User, Image,                                            // below 0x80000000
    System, Pool, Stack, Debugger, Cache,                   // at 0xD0000000
    Kinds
};

class Memory {
public:
    static std::unique_ptr<Memory> create(uint32_t ram_bytes, std::string* error = nullptr);
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;

    uint8_t* base() const { return base_; }                                                     // host address of guest address 0
    PhysicalMemory& physical() { return physical_; }
    uint32_t ram_bytes() const { return physical_.size(); }
    // A pointer the guest gave: any of the views of RAM. Not checked: mapped() is for that.
    template <class T = uint8_t> T* ptr(uint32_t address) const {
        if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
        return reinterpret_cast<T*>(base_ + address);
    }

    // ---- any region. A protection is a PAGE_* value; it is kept as given
    bool mapped(uint32_t address, uint32_t bytes = 1) const;                                    // every byte. All of the window at 0x80000000 counts as there
    uint32_t protection(uint32_t address) const;                                                // 0: no page, or in the window one that is free or lies elsewhere
    void protect(uint32_t address, uint32_t bytes, uint32_t protection);                        // of the pages that are there
    PageUse use(uint32_t address) const;                                                        // Free: no page

    // ---- pages of the user region. Addresses and sizes are multiples of 4 KiB
    bool map(uint32_t address, uint32_t bytes, uint32_t protection = kPageReadWrite, PageUse use = PageUse::User);      // zeroed. False: no RAM left, or a page is taken
    void unmap(uint32_t address, uint32_t bytes);                                               // pages that are not mapped are left alone
    void set_use(uint32_t address, uint32_t bytes, PageUse use);                                // what they count as

    // ---- RAM in one piece, from the top down as the console gives it. A guest address in 0x80000000...; 0: none. `lowest` and `highest` are physical addresses, and the
    // last page may be the one that holds `highest`. Pages of the other regions that are in the way get other physical pages, unless a chip holds them (lock).
    uint32_t allocate_contiguous(uint32_t bytes, uint32_t lowest = 0, uint32_t highest = 0xFFFFFFFF, uint32_t alignment = kPage, uint32_t protection = kPageReadWrite);
    uint32_t free_contiguous(uint32_t address);                                                 // from that page to the end of its allocation. How many pages
    uint32_t contiguous_size(uint32_t address) const;                                           // from that page to the end of its allocation; 0: none
    // What the next executable finds again at the same address. It runs in a memory of its own: the program that starts it takes persistent() from this one, and gives it to
    // restore() of the new one before the title runs. False: some page was taken for good, and that piece is not there.
    struct Piece { uint32_t address, protection; bool ends; std::vector<uint8_t> bytes; };      // whole pages; ends: the allocation does not go on behind it
    void persist(uint32_t address, uint32_t bytes, bool keep);                                  // marks pages, or takes the mark away
    bool persists(uint32_t address) const;
    std::vector<Piece> persistent() const;
    bool restore(const std::vector<Piece>& pieces);
    // The graphics chip's instance memory, 64 KiB below the page database: the guest address behind its last byte. With a size only that much of its end stays; the rest
    // becomes free, though not for allocate_contiguous. 0xFFFFFFFF: all that it has.
    uint32_t claim_instance_memory(uint32_t bytes);

    // ---- the kernel's data: pool, objects, stacks. Zeroed, 16-byte aligned. 0: none. More than 4080 bytes take whole pages, less shares a page with others.
    // An alignment of a page or more is what stacks ask for, and counts as one.
    uint32_t allocate_system(uint32_t bytes, uint32_t alignment = 16);
    bool free_system(uint32_t address);                                                         // false: nothing begins there
    uint32_t system_size(uint32_t address) const;                                               // of the block or the pages that begin there; 0: none
    // Whole pages. With `guard` an address without a page stays free below them.
    uint32_t allocate_pages(uint32_t bytes, PageUse use, uint32_t protection = kPageReadWrite, uint32_t alignment = kPage, bool guard = false);
    // Gives back the pages of an allocation that `bytes` from `address` on touch, or with 0 all from there to its end. How many
    uint32_t release_pages(uint32_t address, uint32_t bytes = 0);

    // ---- RAM by its physical address
    uint32_t physical_address(uint32_t address) const;                                          // 0xFFFFFFFF: not in RAM
    uint32_t guest_address(uint32_t physical) const;                                            // where the game sees that byte: in the window, or in another region
    void lock(uint32_t physical, bool locked);                                                  // one page, counted: while a chip has it, it keeps its number
    uint32_t locks(uint32_t physical) const;
    uint32_t free_pages() const { return pages(PageUse::Free); }
    uint32_t pages(PageUse use) const { return counts_[size_t(use)]; }
    void show_free_pages(uint32_t address);                                                     // a 32-bit variable of the guest that has the number from now on

private:
    struct Page {                                                                               // of RAM
        uint32_t owner = 0;                                                                     // the guest address of its bytes when they are not in the window
        uint16_t protection = 0, locks = 0;                                                     // protection: of the page in the window
        PageUse use = PageUse::Free;
        bool last = false, kept = false;                                                        // the end of a contiguous allocation; persist()
    };
    struct Place { uint16_t page = 0, bits = 0; };                                              // of an address: number of its page of RAM + 1; protection and marks
    struct Small {                                                                              // a page of blocks: 256 places of 16 bytes, the first not used
        std::array<uint16_t, 256> size{};                                                       // of the block that begins there, in units of 8 bytes; 0: none
        uint32_t blocks = 0, room = 256;                                                        // room: no run of free places is longer
    };
    Memory() = default;

    Place* place(uint32_t address);
    const Place* place(uint32_t address) const { return const_cast<Memory*>(this)->place(address); }
    const Page* page_at(uint32_t address) const;                                                // null: no page of RAM there
    void become(uint32_t page, const Page& next);
    void release(uint32_t page);
    uint32_t lowest_free();
    bool back(uint32_t address, uint32_t count, uint32_t protection, PageUse use);
    void vacate(uint32_t address, uint32_t count);
    void take_run(uint32_t page, uint32_t count, uint32_t protection);
    bool is_free(uint32_t page) const { return free_[page / 64] >> page % 64 & 1; }
    bool can_move(uint32_t page) const { return ram_[page].owner && !ram_[page].locks; }
    void add_hole(uint32_t first, uint32_t count);
    uint32_t allocate_small(uint32_t bytes, uint32_t alignment);

    std::unique_ptr<ArenaMemory> arena_;
    uint8_t* base_ = nullptr;
    PhysicalMemory physical_;

    std::vector<Page> ram_;                                                                     // by physical page
    std::vector<uint64_t> free_;                                                                // a bit for each free one
    uint32_t lowest_ = 0;                                                                       // no word of free_ below this one has a bit
    std::array<uint32_t, size_t(PageUse::Kinds)> counts_{};
    uint32_t shown_ = 0;                                                                        // show_free_pages
    uint32_t backed_ = 0;                                                                       // places without a page whose memory the host still has
    uint32_t contiguous_end_ = 0, instance_begin_ = 0, instance_end_ = 0;                       // pages

    std::vector<Place> user_, system_;                                                          // by page of the region
    std::map<uint32_t, uint32_t> holes_;                                                        // free addresses of the system region: first page, count
    std::map<uint32_t, Small> small_;                                                           // by the address of the page
};

}  // namespace nue::legacy::xbox
