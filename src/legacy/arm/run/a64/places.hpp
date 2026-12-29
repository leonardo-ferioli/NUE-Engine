// Which module is at an address. Any number of threads ask while one changes it, and none of them waits.
//
// There are two sides. The one that counts is written at `version`, whose lowest bit names it. A writer fills the other side and then counts `version` up. A reader looks at
// the side that counts, and afterwards at `version` once more: when it is the same, nobody has begun to write on that side meanwhile, because a writer does so only after one
// more step of `version`. Else it looks again. Every word is atomic, written with release and read with acquire, so who sees a new word also sees the step before it.
#pragma once
#include "table.hpp"

#include <span>

namespace nue::legacy::arm::a64_run {

struct Place { uint64_t image, bytes; const Table* table; };

class Places {
public:
    Places();
    // False: no module is there.
    bool at(uint64_t address, Place& place) const {
        for (;;) {
            const uint64_t version = version_.load(std::memory_order_acquire);
            const Side& s = sides_[version & 1];
            // Modules are megabytes long: the address in units of 2 MB says nearly always which one it is. 0: none has a byte with such an address.
            const uint32_t guess = s.guess[address >> kUnit & kMask].load(std::memory_order_acquire);
            const bool found = guess && (is(s.rows.load(std::memory_order_acquire)[guess - 1], address, place) || search(s, address, place));
            if (version_.load(std::memory_order_relaxed) == version) [[likely]] return found;
        }
    }
    void replace(std::span<const Place> places);                            // by address. One caller at a time; they do not overlap
private:
    static constexpr uint32_t kUnit = 21, kMask = 255;
    struct Row { std::atomic<uint64_t> image{0}, bytes{0}; std::atomic<const Table*> table{nullptr}; };
    struct Side {
        std::atomic<const Row*> rows{nullptr};
        std::atomic<uint32_t> count{0};
        std::atomic<uint16_t> guess[kMask + 1] = {};
        Row* own = nullptr;                                                 // the writer's: the same rows, and how many there is room for
        uint32_t room = 0;
    };
    static bool is(const Row& r, uint64_t address, Place& place) {
        const uint64_t image = r.image.load(std::memory_order_acquire), bytes = r.bytes.load(std::memory_order_acquire);
        if (address - image >= bytes) return false;
        place = {image, bytes, r.table.load(std::memory_order_acquire)};
        return true;
    }
    static bool search(const Side& s, uint64_t address, Place& place);
    void make_room(Side& s, uint32_t count);

    Side sides_[2];
    std::atomic<uint64_t> version_{0};
    std::vector<std::unique_ptr<Row[]>> all_;                               // rows that became too few stay: somebody may be reading them. Each list has twice the room of the last
};

}  // namespace nue::legacy::arm::a64_run
