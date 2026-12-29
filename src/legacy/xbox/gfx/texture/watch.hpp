// Whether the memory of a texture has changed since it was given to the renderer. The game writes without telling anybody, so its bytes are read again and compared
// with the numbers they had. README.md has the rule, and what it cannot see.
#pragma once
#include "nue_legacy/xbox/device.hpp"
#include "texture/hash.hpp"

#include <array>
#include <vector>

namespace nue::legacy::xbox::gfx::tex {

// What the chip itself wrote, page by page. Those pages are compared in full the next time, whatever the turn says.
class ChipWrites {
public:
    explicit ChipWrites(uint32_t ram_bytes) : pages_((ram_bytes + kPage - 1) / kPage) {}
    void add(uint32_t physical, uint32_t bytes);
    uint64_t now() const { seen_ = true; return clock_; }
    uint64_t latest(uint32_t page) const { return page < pages_.size() ? pages_[page] : 0; }

private:
    std::vector<uint64_t> pages_;                                   // the clock of the last write
    uint64_t clock_ = 0;
    mutable bool seen_ = true;                                      // somebody asked for the time since the last write
    uint32_t last_ = 0, last_bytes_ = 0;
};

class Watch {
public:
    // Takes the numbers of `bytes` bytes at `physical`. The range has to be there.
    void start(const PhysicalMemory& ram, const ChipWrites& chip, uint32_t physical, uint32_t bytes, uint64_t frame);
    // Compares, as much as is due. True: something is different, and changed() says where until the next call.
    bool look(const PhysicalMemory& ram, const ChipWrites& chip, uint64_t frame);
    // Whether a page that has something of these bytes, counted from the first one, was different.
    bool changed(uint32_t at, uint32_t bytes) const;
    uint64_t compared() const { return compared_; }                 // bytes, since start()

    static constexpr uint32_t kSmall = 64 * 1024;                   // up to here it is compared in full once per frame
    static constexpr uint64_t kLively = 8;                          // frames after a change, or after start(), for which it is as if it were small

private:
    struct Page { std::array<uint64_t, kPageParts> part{}; bool changed = false; };
    uint32_t page_begin(uint32_t n) const { return n == 0 ? physical_ % kPage : 0; }
    uint32_t page_end(uint32_t n) const { return n + 1 == pages_.size() ? (physical_ + bytes_ - 1) % kPage + 1 : kPage; }
    void compare(const PhysicalMemory& ram, uint32_t n, uint32_t first_part, uint32_t parts);

    uint32_t physical_ = 0, bytes_ = 0;
    std::vector<Page> pages_;
    uint32_t turn_ = 0;                                             // the part that is compared next
    uint64_t clock_ = 0;                                            // of the chip's writes that are already accounted for
    uint64_t start_ = 0, changed_at_ = 0, looked_ = 0;              // frames
    bool ever_changed_ = false, any_ = false;
    uint64_t compared_ = 0;
};

}  // namespace nue::legacy::xbox::gfx::tex
