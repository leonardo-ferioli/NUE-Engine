// A set of addresses, kept as ranges that do not touch.
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <vector>

namespace nue::legacy::ps4::memory {

struct Range {
    uint64_t first = 0, end = 0;
    uint64_t size() const { return end - first; }
};

class RangeSet {
public:
    bool empty() const { return ranges_.empty(); }
    size_t count() const { return ranges_.size(); }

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
            const uint64_t a = it->first, b = it->second;
            it = ranges_.erase(it);
            if (a < first) ranges_[a] = first;
            if (b > end) { ranges_[end] = b; break; }
        }
    }

    bool contains(uint64_t first, uint64_t end) const {                 // all of it
        const auto it = ranges_.upper_bound(first);
        return it != ranges_.begin() && std::prev(it)->second >= end;
    }
    bool touches(uint64_t first, uint64_t end) const {                  // any of it
        const auto it = ranges_.lower_bound(end);
        return it != ranges_.begin() && std::prev(it)->second > first;
    }
    std::vector<Range> parts(uint64_t first, uint64_t end) const {      // what the set has of these addresses
        std::vector<Range> out;
        auto it = ranges_.upper_bound(first);
        if (it != ranges_.begin()) --it;
        for (; it != ranges_.end() && it->first < end; ++it) {
            const uint64_t a = std::max(first, it->first), b = std::min(end, it->second);
            if (a < b) out.push_back({a, b});
        }
        return out;
    }
    std::vector<Range> gaps(uint64_t first, uint64_t end) const {       // and what it does not have
        std::vector<Range> out;
        for (const Range& r : parts(first, end)) {
            if (r.first > first) out.push_back({first, r.first});
            first = r.end;
        }
        if (first < end) out.push_back({first, end});
        return out;
    }

    // The first place for `size` bytes at a multiple of `alignment`, not before `from`. ~0: none.
    uint64_t fit(uint64_t from, uint64_t size, uint64_t alignment) const {
        auto it = ranges_.upper_bound(from);
        if (it != ranges_.begin()) --it;
        for (; it != ranges_.end(); ++it) {
            const uint64_t start = std::max(from, it->first), over = start % alignment;
            if (over && alignment - over > ~0ull - start) return ~0ull;
            const uint64_t at = over ? start + (alignment - over) : start;
            if (at < it->second && it->second - at >= size) return at;
        }
        return ~0ull;
    }
    Range largest() const {
        Range best;
        for (const auto& [first, end] : ranges_) if (end - first > best.size()) best = {first, end};
        return best;
    }

private:
    std::map<uint64_t, uint64_t> ranges_;                               // first, end
};

}  // namespace nue::legacy::ps4::memory
