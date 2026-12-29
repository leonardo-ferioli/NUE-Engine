// The blocks of the memory pools (books.hpp): 64 KiB of physical memory each, any of them behind any address of a pool.
#include "memory/books.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::ps4::system::memory {
namespace {

// The pool that has all of it. Null: none has.
std::vector<uint64_t>* pool_with(Books& b, uint64_t first, uint64_t end, uint64_t& start) {
    const Range* r = b.ranges.at(first);
    if (!r || r->kind != RangeKind::Pool || !whole(first, kBlock) || !whole(end, kBlock)) return nullptr;
    std::vector<uint64_t>& blocks = b.pools.at(r->object);
    start = r->address - r->offset;
    return end <= start + blocks.size() * kBlock ? &blocks : nullptr;
}
// Shows blocks[from] and the ones after it at `address`, neighbours in one call. How many were shown before the host refused.
size_t show(uint64_t address, const uint64_t* physical, size_t count, uint32_t protection) {
    for (size_t i = 0; i < count;) {
        size_t n = 1;
        while (i + n < count && physical[i + n] == physical[i] + n * kBlock) ++n;
        if (!map_physical(address + i * kBlock, n * kBlock, physical[i], protection)) return i;
        i += n;
    }
    return count;
}

}  // namespace

int32_t commit_blocks(Books& b, uint64_t first, uint64_t end, int32_t memory_type, uint32_t protection) {
    uint64_t start = 0;
    std::vector<uint64_t>* pool = pool_with(b, first, end, start);
    if (!pool) return kEINVAL;
    if (first >= end) return 0;
    const auto at = pool->begin() + static_cast<ptrdiff_t>((first - start) / kBlock);
    const size_t count = size_t((end - first) / kBlock);
    if (std::any_of(at, at + static_cast<ptrdiff_t>(count), [](uint64_t p) { return p != kNowhere; })) return kEBUSY;
    std::vector<uint64_t> blocks;
    if (!b.blocks.take(count, memory_type, blocks)) {
        const PoolBlockStats s = b.blocks.stats();
        NUE_LOGW("ps4", "the title commits %llu blocks of 64 KiB, and its memory pools have %d left", ull(count), s.available_cached + s.available_flushed);
        return kENOMEM;
    }
    if (const size_t shown = show(first, blocks.data(), count, protection); shown < count) {
        if (shown) unmap_physical(first, shown * kBlock);
        for (const uint64_t p : blocks) b.blocks.give(p, memory_type);
        return kENOMEM;
    }
    std::copy(blocks.begin(), blocks.end(), at);
    b.ranges.change(first, end, [&](Range& r) { r.traits |= kCommitted; r.memory_type = memory_type; r.protection = protection; });
    return 0;
}

int32_t decommit_blocks(Books& b, uint64_t first, uint64_t end) {
    uint64_t start = 0;
    std::vector<uint64_t>* pool = pool_with(b, first, end, start);
    if (!pool) return kEINVAL;
    for (const Range& r : b.ranges.parts(first, end)) {
        if (!r.has(kCommitted)) continue;
        if (!unmap_physical(r.address, r.bytes)) return kENOMEM;        // the bridge has said why
        for (uint64_t done = 0; done < r.bytes; done += kBlock) {
            uint64_t& block = (*pool)[size_t((r.offset + done) / kBlock)];
            b.blocks.give(block, r.memory_type);
            block = kNowhere;
        }
        b.ranges.change(r.address, r.end(), [](Range& x) { x.traits &= uint8_t(~kCommitted); x.memory_type = 0; x.protection = 0; });
    }
    return 0;
}

// The blocks change their address and keep what they hold.
int32_t move_blocks(Books& b, uint64_t to, uint64_t from, uint64_t bytes) {
    uint64_t to_start = 0, from_start = 0;
    std::vector<uint64_t>* target = pool_with(b, to, to + bytes, to_start);
    std::vector<uint64_t>* source = pool_with(b, from, from + bytes, from_start);
    if (!target || !source) return kEINVAL;
    const size_t count = size_t(bytes / kBlock), into = size_t((to - to_start) / kBlock), out_of = size_t((from - from_start) / kBlock);
    for (size_t i = 0; i < count; ++i) {
        if ((*target)[into + i] != kNowhere) return kEBUSY;
        if ((*source)[out_of + i] == kNowhere) return kEINVAL;
    }
    for (const Range& r : b.ranges.parts(from, from + bytes)) {         // each has one protection and one type
        const uint64_t there = to + (r.address - from);
        const uint64_t* physical = source->data() + r.offset / kBlock;
        const size_t n = size_t(r.bytes / kBlock);
        if (!unmap_physical(r.address, r.bytes)) return kENOMEM;        // first, for the hosts that can show memory only once
        if (const size_t shown = show(there, physical, n, r.protection); shown < n) {
            if (shown) unmap_physical(there, shown * kBlock);
            show(r.address, physical, n, r.protection);
            return kENOMEM;
        }
        std::copy(physical, physical + n, target->begin() + static_cast<ptrdiff_t>((there - to_start) / kBlock));
        std::fill_n(source->begin() + static_cast<ptrdiff_t>(r.offset / kBlock), n, kNowhere);
        b.ranges.change(there, there + r.bytes, [&](Range& x) { x.traits |= kCommitted; x.memory_type = r.memory_type; x.protection = r.protection; });
        b.ranges.change(r.address, r.end(), [](Range& x) { x.traits &= uint8_t(~kCommitted); x.memory_type = 0; x.protection = 0; });
    }
    return 0;
}

}  // namespace nue::legacy::ps4::system::memory
