// A set of addresses, kept as ranges that do not touch.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <iterator>
#include <map>

namespace nue::legacy::xone::kernel {

class AddressRanges {
public:
    void add(uint64_t first, uint64_t end) {
        if (first >= end) return;
        auto it = ranges_.upper_bound(first);
        if (it != ranges_.begin() && std::prev(it)->second >= first) { --it; first = it->first; }
        while (it != ranges_.end() && it->first <= end) { end = std::max(end, it->second); it = ranges_.erase(it); }
        ranges_[first] = end;
    }
    void remove(uint64_t first, uint64_t end) {
        if (first >= end) return;
        auto it = ranges_.upper_bound(first);
        if (it != ranges_.begin() && std::prev(it)->second > first) --it;
        while (it != ranges_.end() && it->first < end) {
            const auto [a, b] = *it;
            it = ranges_.erase(it);
            if (a < first) ranges_[a] = first;
            if (b > end) ranges_[end] = b;
        }
    }
    uint64_t next(uint64_t at) const {                      // the first address of the set from `at` on; ~0: none
        const auto it = ranges_.upper_bound(at);
        if (it != ranges_.begin() && std::prev(it)->second > at) return at;
        return it == ranges_.end() ? ~0ull : it->first;
    }
    bool touches(uint64_t first, uint64_t end) const { return next(first) < end; }
    uint64_t end_of(uint64_t at) const { return std::prev(ranges_.upper_bound(at))->second; }       // `at` is in the set

private:
    std::map<uint64_t, uint64_t> ranges_;                   // first, end
};

// The same, for a set that others ask about all the time without its lock: `perhaps` is false when none of the bytes are in it, as long as whoever changes the set
// did so before the asker could get the address.
class AskedRanges {
public:
    void add(uint64_t first, uint64_t end) {
        if (first >= end) return;
        remove(first, end);
        for (uint64_t g = first / kGranule; g <= (end - 1) / kGranule; ++g) if (!holds(g)) count(g).fetch_add(1, std::memory_order_release);
        ranges_.add(first, end);
    }
    void remove(uint64_t first, uint64_t end) {
        for (uint64_t a = ranges_.next(first); a < end; a = ranges_.next(a)) {
            const uint64_t b = std::min(ranges_.end_of(a), end);
            ranges_.remove(a, b);
            for (uint64_t g = a / kGranule; g <= (b - 1) / kGranule; ++g) if (!holds(g)) count(g).fetch_sub(1, std::memory_order_release);
        }
    }
    bool touches(uint64_t first, uint64_t end) const { return ranges_.touches(first, end); }
    bool perhaps(uint64_t first, uint64_t end) const {
        for (uint64_t g = first / kGranule; g <= (end - 1) / kGranule; ++g) if (count(g).load(std::memory_order_acquire)) return true;
        return false;
    }

private:
    static constexpr uint64_t kGranule = 65536, kCounts = 65536;            // two addresses share a count when they are a multiple of 4 GiB apart
    std::atomic<uint32_t>& count(uint64_t granule) const { return counts_[granule % kCounts]; }
    bool holds(uint64_t granule) const { return ranges_.touches(granule * kGranule, (granule + 1) * kGranule); }
    AddressRanges ranges_;
    mutable std::atomic<uint32_t> counts_[kCounts]{};       // how many granules of the set, of those that share it
};

}  // namespace nue::legacy::xone::kernel
