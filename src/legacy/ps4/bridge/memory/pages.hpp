// What each page of the console is now, in a byte that hold_memory reads without a lock. Written with the window's lock only. The table is made in parts of 64 MiB, as they
// are used, and a part stays.
#pragma once
#include "nue_legacy/ps4/bridge/memory.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>

namespace nue::legacy::ps4::memory {

enum class Access : uint8_t { None, Read, ReadWrite };                  // what the host lets the process do
inline Access access_of(uint32_t protection) {
    return protection & (kCpuWrite | kGpuWrite) ? Access::ReadWrite : protection & (kCpuRead | kCpuExecute | kGpuRead) ? Access::Read : Access::None;
}

inline constexpr uint8_t kProtectionBits = kCpuRead | kCpuWrite | kCpuExecute | kGpuRead | kGpuWrite;
inline constexpr uint8_t kShown = 0x08;                                 // physical memory; without it the page's own
inline constexpr uint8_t kThere = 0x40;                                 // committed or shown
inline constexpr uint8_t kMayRead = 0x80;                               // it can be read, and no change is about to end that
inline uint8_t state_of(uint32_t protection) { return uint8_t(kThere | (protection & kProtectionBits) | (access_of(protection) != Access::None ? kMayRead : 0)); }
inline bool leaving(uint8_t state) { return (state & (kThere | kMayRead)) == kThere && (state & kProtectionBits); }        // readable still, and a change waits

class PageTable {
public:
    PageTable() : parts_(new std::atomic<std::atomic<uint8_t>*>[kParts]{}) {}
    ~PageTable() { for (uint64_t i = 0; i < kParts; ++i) delete[] parts_[i].load(std::memory_order_relaxed); }
    PageTable(const PageTable&) = delete;
    PageTable& operator=(const PageTable&) = delete;

    uint8_t at(uint64_t address) const {
        const std::atomic<uint8_t>* part = address < kGpuAddressLimit ? parts_[address / kPartBytes].load(std::memory_order_acquire) : nullptr;
        return part ? part[address / kPage % kPagesPerPart].load(std::memory_order_acquire) : uint8_t(0);
    }
    bool all(uint64_t first, uint64_t end, uint8_t bits) const { return every(first, end, [bits](uint8_t s) { return (s & bits) == bits; }); }
    bool any(uint64_t first, uint64_t end, uint8_t bits) const { return !every(first, end, [bits](uint8_t s) { return !(s & bits); }); }
    // Where the pages from `at` on, up to `end`, stop being the same in what `key` makes of their state.
    template <typename F> uint64_t run(uint64_t at_address, uint64_t end, F&& key) const {
        const auto first = key(at(at_address));
        do at_address += kPage; while (at_address < end && key(at(at_address)) == first);
        return at_address;
    }

    template <typename F> void change(uint64_t first, uint64_t end, F&& next) {
        while (first < end) {
            const uint64_t stop = std::min(end, (first / kPartBytes + 1) * kPartBytes);
            std::atomic<uint8_t>* part = parts_[first / kPartBytes].load(std::memory_order_relaxed);
            if (!part) {
                if (!next(uint8_t(0))) { first = stop; continue; }
                part = new std::atomic<uint8_t>[kPagesPerPart]{};
                parts_[first / kPartBytes].store(part, std::memory_order_release);
            }
            for (; first < stop; first += kPage) {
                std::atomic<uint8_t>& page = part[first / kPage % kPagesPerPart];
                page.store(next(page.load(std::memory_order_relaxed)), std::memory_order_release);
            }
        }
    }
    void fill(uint64_t first, uint64_t end, uint8_t state) { change(first, end, [state](uint8_t) { return state; }); }

private:
    static constexpr uint64_t kPagesPerPart = 4096, kPartBytes = kPagesPerPart * kPage, kParts = kGpuAddressLimit / kPartBytes;

    template <typename F> bool every(uint64_t first, uint64_t end, F&& good) const {
        while (first < end) {
            const uint64_t stop = std::min(end, (first / kPartBytes + 1) * kPartBytes);
            const std::atomic<uint8_t>* part = first < kGpuAddressLimit ? parts_[first / kPartBytes].load(std::memory_order_acquire) : nullptr;
            if (!part) { if (!good(uint8_t(0))) return false; first = stop; continue; }
            for (; first < stop; first += kPage) if (!good(part[first / kPage % kPagesPerPart].load(std::memory_order_acquire))) return false;
        }
        return true;
    }

    std::unique_ptr<std::atomic<std::atomic<uint8_t>*>[]> parts_;
};

}  // namespace nue::legacy::ps4::memory
