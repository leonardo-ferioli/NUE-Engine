// Direct memory and the blocks of the pools (direct_book.hpp).
#include "memory/direct_book.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ps4::system::memory {

uint64_t DirectBook::allocate(uint64_t from, uint64_t to, uint64_t bytes, uint64_t alignment, int32_t type) {
    uint64_t at = up(from, alignment);
    for (const auto& [start, r] : ranges_) {
        if (r.end <= at) continue;
        if (start >= at && start - at >= bytes) break;
        at = up(r.end, alignment);
    }
    if (at >= to || to - at < bytes) return kNowhere;
    add(at, at + bytes, type);
    return at;
}
void DirectBook::add(uint64_t start, uint64_t end, int32_t type) {
    auto next = ranges_.lower_bound(start);
    if (next != ranges_.end() && next->first == end && next->second.type == type) { end = next->second.end; next = ranges_.erase(next); }
    if (next != ranges_.begin()) {
        DirectRange& before = std::prev(next)->second;
        if (before.end == start && before.type == type) { before.end = end; return; }
    }
    ranges_[start] = {start, end, type};
}
void DirectBook::release(uint64_t start, uint64_t end) {
    if (start >= end) return;
    auto it = ranges_.upper_bound(start);
    if (it != ranges_.begin()) --it;
    while (it != ranges_.end() && it->first < end) {
        const DirectRange r = it->second;
        if (r.end <= start) { ++it; continue; }
        it = ranges_.erase(it);
        if (r.start < start) ranges_[r.start] = {r.start, start, r.type};
        if (r.end > end) { ranges_[end] = {end, r.end, r.type}; return; }
    }
}
bool DirectBook::covers(uint64_t start, uint64_t end) const {
    for (DirectRange r; start < end; start = r.end) if (!find(start, false, r)) return false;
    return true;
}
bool DirectBook::has_type(uint64_t start, uint64_t end, int32_t type) const {
    for (DirectRange r; start < end && find(start, true, r) && r.start < end; start = r.end) if (r.type == type) return true;
    return false;
}
void DirectBook::set_type(uint64_t start, uint64_t end, int32_t type) {
    std::vector<DirectRange> there;
    uint64_t at = start;
    for (DirectRange r; at < end && find(at, true, r) && r.start < end; at = r.end) there.push_back({std::max(r.start, start), std::min(r.end, end), type});
    for (const DirectRange& r : there) { release(r.start, r.end); add(r.start, r.end, type); }
}
bool DirectBook::find(uint64_t address, bool or_next, DirectRange& out) const {
    const auto next = ranges_.upper_bound(address);
    if (next != ranges_.begin() && address < std::prev(next)->second.end) { out = std::prev(next)->second; return true; }
    if (!or_next || next == ranges_.end()) return false;
    out = next->second;
    return true;
}
DirectRange DirectBook::largest_gap(uint64_t from, uint64_t to, uint64_t alignment) const {
    DirectRange best;
    const auto gap = [&](uint64_t start, uint64_t end) {
        start = up(std::max(start, from), alignment);
        end = std::min(end, to);
        if (start < end && end - start > best.end - best.start) best = {start, end, 0};
    };
    uint64_t at = 0;
    for (const auto& [start, r] : ranges_) { gap(at, start); at = r.end; }
    gap(at, to);
    return best;
}

// ---------------------------------------------------------------------------------------------------- blocks

void PoolBlocks::add(uint64_t physical, uint64_t bytes) {
    owned_[physical] = physical + bytes;
    for (uint64_t done = 0; done < bytes; done += kBlock) free_flushed_.insert(physical + done);
}
bool PoolBlocks::owns_any(uint64_t start, uint64_t end) const {
    const auto next = owned_.lower_bound(end);
    return next != owned_.begin() && std::prev(next)->second > start;
}
bool PoolBlocks::take(size_t count, int32_t type, std::vector<uint64_t>& out) {
    if (count > free_cached_.size() + free_flushed_.size()) return false;
    if (type != kWriteBackOnion && count > free_flushed_.size()) free_flushed_.merge(free_cached_);       // the console flushes them now
    std::set<uint64_t>& first = type == kWriteBackOnion ? free_cached_ : free_flushed_;
    std::set<uint64_t>& then = type == kWriteBackOnion ? free_flushed_ : free_cached_;
    out.reserve(out.size() + count);
    for (size_t i = 0; i < count; ++i) {
        std::set<uint64_t>& from = first.empty() ? then : first;
        out.push_back(*from.begin());
        from.erase(from.begin());
    }
    (cached(type) ? used_cached_ : used_flushed_) += static_cast<int32_t>(count);
    return true;
}
void PoolBlocks::give(uint64_t physical, int32_t type) {
    (cached(type) ? free_cached_ : free_flushed_).insert(physical);
    --(cached(type) ? used_cached_ : used_flushed_);
}
void PoolBlocks::change_type(size_t count, int32_t from, int32_t to) {
    (cached(from) ? used_cached_ : used_flushed_) -= static_cast<int32_t>(count);
    (cached(to) ? used_cached_ : used_flushed_) += static_cast<int32_t>(count);
}
PoolBlockStats PoolBlocks::stats() const {
    return {static_cast<int32_t>(free_flushed_.size()), static_cast<int32_t>(free_cached_.size()), used_flushed_, used_cached_};
}

}  // namespace nue::legacy::ps4::system::memory
