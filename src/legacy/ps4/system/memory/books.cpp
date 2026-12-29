// Mapping, unmapping and protecting: the books and the window change together (books.hpp). The blocks of the pools are in pool_books.cpp.
#include "memory/books.hpp"

#include "module.hpp"

#include "nue/core.h"

#include <algorithm>
#include <string>

namespace nue::legacy::ps4::system::memory {

Books& books() { static auto* b = new Books; return *b; }               // never destroyed: threads of the title may still run when the process ends

const Space& window() {
    if (!space().size) {
        SpaceConfig config;
        if (system_configuration().neo) config.physical_bytes = 5888 * kMiB;                       // more than any title gets of it; it costs nothing
        std::string error;
        if (!create_space(config, &error)) NUE_LOGE("ps4", "%s", error.c_str());
    }
    return space();
}

uint64_t shown_elsewhere(const Books& b, uint64_t physical, uint64_t bytes, uint64_t first, uint64_t end) {
    const auto outside = [&](uint64_t address, uint64_t from, uint64_t size) -> uint64_t {
        const uint64_t low = std::max(from, physical), high = std::min(from + size, physical + bytes);
        if (low >= high) return 0;
        const uint64_t at = address + (low - from), stop = at + (high - low);
        return at < first ? at : stop > end ? std::max(at, end) : 0;
    };
    for (const auto& [address, r] : b.ranges.all()) {
        if (r.kind == RangeKind::Direct) {
            if (const uint64_t at = outside(address, r.offset, r.bytes)) return at;
        } else if (r.kind == RangeKind::Pool && r.has(kCommitted)) {
            const std::vector<uint64_t>& blocks = b.pools.at(r.object);
            for (uint64_t done = 0; done < r.bytes; done += kBlock)
                if (const uint64_t at = outside(address + done, blocks[size_t((r.offset + done) / kBlock)], kBlock)) return at;
        }
    }
    return 0;
}

namespace {

// Whether these ranges may go. Only whole pools do. A thread's stack is the bridge's, which gives it back when the thread ends.
int32_t may_go(const Books& b, const std::vector<Range>& there, uint64_t first, uint64_t end) {
    for (const Range& r : there) {
        if (r.kind != RangeKind::Pool) continue;
        const uint64_t start = r.address - r.offset;
        if (start < first || start + b.pools.at(r.object).size() * kBlock > end) return kEINTR;
    }
    return 0;
}
bool a_threads_own(const Range& r) { return r.kind == RangeKind::Stack && r.has(kForeign); }

void forget_pools(Books& b, const std::vector<Range>& there) {
    for (const Range& r : there) {
        if (r.kind != RangeKind::Pool) continue;
        if (r.has(kCommitted)) {
            const std::vector<uint64_t>& blocks = b.pools.at(r.object);
            for (uint64_t done = 0; done < r.bytes; done += kBlock) b.blocks.give(blocks[size_t((r.offset + done) / kBlock)], r.memory_type);
        }
    }
    for (const Range& r : there) if (r.kind == RangeKind::Pool) b.pools.erase(r.object);
}

// The addresses for a mapping: afterwards they are reserved in the window and nobody's in the books. The pages that were there are still there.
int32_t place(Books& b, Request& q) {
    window();
    if (!(q.flags & kMapFixed)) {
        const uint64_t at = reserve_range(q.address ? q.address : kFirstPlace, q.bytes, std::max(q.alignment, kPage), false);
        if (!at) {
            NUE_LOGW("ps4", "no room among the title's addresses for %llu KiB more (%s)", ull(q.bytes >> 10), q.name);
            return kENOMEM;
        }
        q.address = at;
        return 0;
    }
    const uint64_t first = q.address, end = q.address + q.bytes;
    const std::vector<Range> there = b.ranges.parts(first, end);
    if ((q.flags & kMapNoOverwrite) && !there.empty()) return kENOMEM;
    if (const int32_t error = may_go(b, there, first, end)) return error;
    for (const Range& r : there) {
        if (!a_threads_own(r)) continue;
        NUE_LOGW("ps4", "the title maps %llu KiB at %llx, over the stack of one of its threads: refused", ull(q.bytes >> 10), ull(first));
        return kENOMEM;
    }
    std::vector<AddressRange> holes;
    uint64_t at = first;
    for (const Range& r : there) { if (r.address > at) holes.push_back({at, r.address - at}); at = r.end(); }
    if (at < end) holes.push_back({at, end - at});
    for (size_t i = 0; i < holes.size(); ++i) {
        if (reserve_range(holes[i].address, holes[i].size, 0, true)) continue;
        NUE_LOGW("ps4", "the title maps %llu KiB at %llx, and this process has something of its own at %llx or after it", ull(q.bytes >> 10), ull(first), ull(holes[i].address));
        while (i--) release_range(holes[i].address, holes[i].size);
        return kENOMEM;
    }
    forget_pools(b, there);
    b.ranges.erase(first, end);
    return 0;
}
int32_t give_up(const Request& q) { release_range(q.address, q.bytes); return kENOMEM; }

Range range_of(const Request& q, RangeKind kind, uint32_t protection) {
    Range r;
    r.address = q.address;
    r.bytes = q.bytes;
    r.kind = kind;
    r.protection = protection;
    r.name = q.name;
    return r;
}

// One protection for ranges that are not all neighbours. If the host refuses one of them, those before it get theirs back.
template <class F> int32_t apply(Books& b, const std::vector<Range>& wanted, F&& protection_of) {
    for (size_t i = 0; i < wanted.size(); ++i) {
        const Range& r = wanted[i];
        const uint32_t now = protection_of(r);
        if (protect_pages(r.address, r.bytes, now)) { b.ranges.change(r.address, r.end(), [now](Range& x) { x.protection = now; }); continue; }
        while (i--) {
            const Range& d = wanted[i];
            protect_pages(d.address, d.bytes, d.protection);
            b.ranges.change(d.address, d.end(), [&](Range& x) { x.protection = d.protection; });
        }
        return kENOMEM;
    }
    return 0;
}

}  // namespace

int32_t map_direct(Books& b, Request& q, uint64_t physical, int32_t memory_type) {
    const uint64_t stop = physical + q.bytes;
    if (!b.direct.covers(physical, stop)) return kEACCES;
    if ((q.protection & kWrites) && (memory_type == kWriteBackGarlic || (memory_type == kTypeAsItIs && b.direct.has_type(physical, stop, kWriteBackGarlic)))) return kEACCES;
    if (!window().aliases) {
        const bool replaces = (q.flags & (kMapFixed | kMapNoOverwrite)) == kMapFixed;
        if (const uint64_t other = shown_elsewhere(b, physical, q.bytes, replaces ? q.address : 0, replaces ? q.address + q.bytes : 0)) {
            NUE_LOGW("ps4", "the title maps %llu KiB of direct memory at %llx a second time (they are at %llx), and this system cannot show the same memory at two addresses: refused",
                     ull(q.bytes >> 10), ull(physical), ull(other));
            return kEBUSY;
        }
    }
    if (const int32_t error = place(b, q)) return error;
    const uint32_t protection = q.protection & ~uint32_t(kCpuExecute);  // the console never runs code there
    if (!map_physical(q.address, q.bytes, physical, protection)) return give_up(q);
    if (memory_type != kTypeAsItIs) b.direct.set_type(physical, stop, memory_type);
    Range r = range_of(q, RangeKind::Direct, protection);
    r.offset = physical;
    if (q.flags & kMapNoCoalesce) r.object = ++b.last_object;
    b.ranges.set(std::move(r));
    return 0;
}

int32_t map_flexible(Books& b, Request& q, uint64_t budget, uint8_t traits) {
    if (traits & kCharged) {
        uint64_t used = b.ranges.charged();
        if ((q.flags & (kMapFixed | kMapNoOverwrite)) == kMapFixed) used -= b.ranges.charged(q.address, q.address + q.bytes);
        if (used > budget || q.bytes > budget - used) {
            NUE_LOGW("ps4", "the title wants %llu KiB of flexible memory more, and has %llu left of %llu", ull(q.bytes >> 10), ull(used > budget ? 0 : (budget - used) >> 10), ull(budget >> 10));
            return q.over_budget;
        }
    }
    if (const int32_t error = place(b, q)) return error;
    if ((q.flags & kMapFixed) && !decommit_pages(q.address, q.bytes)) return give_up(q);           // what was there: new pages are zero
    if (!commit_pages(q.address, q.bytes, q.protection)) return give_up(q);
    Range r = range_of(q, q.flags & kMapStack ? RangeKind::Stack : RangeKind::Flexible, q.protection);
    r.traits = traits;
    r.object = ++b.last_object;
    b.ranges.set(std::move(r));
    return 0;
}

int32_t map_nothing(Books& b, Request& q) {
    if (const int32_t error = place(b, q)) return error;
    if ((q.flags & kMapFixed) && !decommit_pages(q.address, q.bytes)) return give_up(q);
    Range r = range_of(q, RangeKind::Reserved, 0);
    if (q.flags & kMapNoCoalesce) r.object = ++b.last_object;
    b.ranges.set(std::move(r));
    return 0;
}

int32_t map_pool(Books& b, Request& q) {
    if (const int32_t error = place(b, q)) return error;
    if ((q.flags & kMapFixed) && !decommit_pages(q.address, q.bytes)) return give_up(q);
    Range r = range_of(q, RangeKind::Pool, 0);
    r.object = ++b.last_object;
    b.pools[r.object].assign(size_t(q.bytes / kBlock), kNowhere);
    b.ranges.set(std::move(r));
    return 0;
}

int32_t unmap(Books& b, uint64_t first, uint64_t end) {
    std::vector<Range> there = b.ranges.parts(first, end);
    if (const int32_t error = may_go(b, there, first, end)) return error;
    const auto stacks = std::remove_if(there.begin(), there.end(), a_threads_own);
    if (stacks != there.end()) NUE_LOGW("ps4", "the title unmaps %llx to %llx, where one of its threads has its stack: that part stays until the thread ends", ull(first), ull(end));
    there.erase(stacks, there.end());
    forget_pools(b, there);
    for (size_t i = 0; i < there.size();) {                             // neighbours go together
        const uint64_t start = there[i].address;
        uint64_t stop = there[i].end();
        while (++i < there.size() && there[i].address == stop) stop = there[i].end();
        release_range(start, stop - start);
        b.ranges.erase(start, stop);
    }
    return 0;
}

int32_t protect(Books& b, uint64_t first, uint64_t end, uint32_t protection) {
    protection &= kAllProtections;
    if (protection & kCpuWrite) protection |= kCpuRead;
    std::vector<Range> wanted;
    for (Range& r : b.ranges.parts(first, end)) {
        if (r.kind == RangeKind::Reserved) continue;                    // nothing is there to protect, and the console says so to nobody
        if (r.kind == RangeKind::Direct && (protection & kWrites) && b.direct.has_type(r.offset, r.offset + r.bytes, kWriteBackGarlic)) return kEACCES;
        if (r.kind == RangeKind::Pool) {                                // only the blocks that are inside as a whole
            const uint64_t from = up(r.address, kBlock), to = down(r.end(), kBlock);
            if (!r.has(kCommitted) || from >= to) continue;
            if ((protection & kWrites) && r.memory_type == kWriteBackGarlic) return kEACCES;
            r.offset += from - r.address;
            r.address = from;
            r.bytes = to - from;
        }
        wanted.push_back(std::move(r));
    }
    return apply(b, wanted, [protection](const Range& r) {
        uint32_t p = protection;
        if (r.kind == RangeKind::Direct || r.kind == RangeKind::Pool) p &= ~uint32_t(kCpuExecute);
        if (r.has(kNeverWritable)) p &= ~kWrites;
        return p;
    });
}

int32_t protect_type(Books& b, uint64_t first, uint64_t end, int32_t memory_type, uint32_t protection) {
    if (memory_type == kWriteBackGarlic && (protection & ~kReads)) return kEACCES;
    std::vector<Range> there = b.ranges.parts(first, end);
    if (there.empty()) return 0;
    const bool pool = there[0].kind == RangeKind::Pool;
    if (pool) {
        const uint64_t start = there[0].address - there[0].offset;
        if (!whole(first, kBlock) || !whole(end, kBlock) || first < start || end > start + b.pools.at(there[0].object).size() * kBlock) return kEINVAL;
        std::erase_if(there, [](const Range& r) { return !r.has(kCommitted); });
    }
    for (const Range& r : there) {
        if (protection & kCpuExecute) return kEACCES;
        if (pool) continue;
        if (r.kind != RangeKind::Direct) return kEOPNOTSUPP;
        if (shown_elsewhere(b, r.offset, r.bytes, r.address, r.end())) return kEBUSY;               // two views of one memory cannot be of two types
    }
    if (const int32_t error = apply(b, there, [protection](const Range&) { return protection; })) return error;
    for (const Range& r : there) {
        if (!pool) { b.direct.set_type(r.offset, r.offset + r.bytes, memory_type); continue; }
        b.blocks.change_type(size_t(r.bytes / kBlock), r.memory_type, memory_type);
        b.ranges.change(r.address, r.end(), [memory_type](Range& x) { x.memory_type = memory_type; });
    }
    return 0;
}

int32_t release_direct(Books& b, uint64_t start, uint64_t end) {
    if (b.blocks.owns_any(start, end)) {
        NUE_LOGW("ps4", "the title gives back direct memory between %llx and %llx, where its memory pools have blocks: refused", ull(start), ull(end));
        return kEBUSY;
    }
    std::vector<AddressRange> views;
    for (const auto& [address, r] : b.ranges.all()) {
        if (r.kind != RangeKind::Direct) continue;
        const uint64_t low = std::max(r.offset, start), high = std::min(r.offset + r.bytes, end);
        if (low < high) views.push_back({address + (low - r.offset), high - low});
    }
    for (const AddressRange& v : views) unmap(b, v.address, v.address + v.size);
    b.direct.release(start, end);
    return 0;
}

}  // namespace nue::legacy::ps4::system::memory
