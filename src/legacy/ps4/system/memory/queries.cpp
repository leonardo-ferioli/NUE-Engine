// What is at an address: the questions of the title, and those of the other parts of the layer (memory.hpp).
//
// The title's images and its threads' stacks come from the bridge, which does not know these books. An image gets in when somebody asks, once: what the title does with its
// addresses afterwards counts. A stack is the title's thread's for as long as that runs, so nothing is written down: only the thread that asks finds its own, unless the part
// that made the thread has noted it.
#include "memory/books.hpp"
#include "memory/functions.hpp"
#include "memory/limits.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include <algorithm>
#include <cstring>
#include <set>

namespace nue::legacy::ps4::system::memory {

void adopt_images() {
    static std::mutex one;                                              // whoever comes second waits until the first has written them down
    static std::set<const Module*> known;
    std::lock_guard turn(one);
    std::vector<Range> fresh;
    for_each_module([&](const Module& m) {
        if (!known.insert(&m).second) return;
        for (const ModuleSegment& s : m.segments) {
            Range r;
            r.address = down(s.address, kPage);
            r.bytes = up(s.address + s.bytes, kPage) - r.address;
            r.kind = RangeKind::Image;
            r.protection = s.protection;
            r.traits = kForeign;
            r.name = m.name.substr(0, kNameBytes - 1);
            if (r.bytes) fresh.push_back(std::move(r));
        }
    });
    if (fresh.empty()) return;
    Books& b = books();
    std::lock_guard lock(b.mutex);
    for (Range& r : fresh) {
        if (!b.ranges.parts(r.address, r.end()).empty()) continue;      // two segments in one page, or somebody has noted it
        r.object = ++b.last_object;
        b.ranges.set(std::move(r));
    }
}

namespace {

Range own_stack() {
    Range r;
    const Thread* t = current_thread_or_null();
    if (!t || t->stack_low >= t->stack_high) return r;
    r.address = down(t->stack_low, kPage);
    r.bytes = up(t->stack_high, kPage) - r.address;
    r.kind = RangeKind::Stack;
    r.protection = kCpuRead | kCpuWrite;
    r.traits = kForeign;
    r.name = t->id == 1 ? "main stack" : "anon";
    return r;
}
// With the lock. `or_next`: the first range behind the address, when nothing is there.
bool find(const Books& b, const Range& stack, uint64_t address, bool or_next, Range& out) {
    const Range* r = b.ranges.at(address);
    const bool on_stack = address - stack.address < stack.bytes;
    if (!r && !on_stack) {
        if (!or_next) return false;
        r = b.ranges.after(address);
        if (stack.bytes && stack.address > address && (!r || stack.address < r->address)) r = &stack;
        if (!r) return false;
    }
    out = r ? *r : stack;
    return true;
}
// Direct memory of several types behind one range is shown type by type.
void cut_to_type(const Books& b, uint64_t address, Range& r) {
    DirectRange d;
    if (r.kind != RangeKind::Direct || !b.direct.find(r.offset + (std::max(address, r.address) - r.address), false, d)) return;
    const uint64_t low = std::max(d.start, r.offset), high = std::min(d.end, r.offset + r.bytes);
    r.address += low - r.offset;
    r.bytes = high - low;
    r.offset = low;
    r.memory_type = d.type;
}
uint8_t bits_of(const Range& r) {
    switch (r.kind) {
    case RangeKind::Direct: return kIsDirect | kIsCommitted;
    case RangeKind::Stack: return kIsFlexible | kIsStack | kIsCommitted;
    case RangeKind::Flexible: case RangeKind::Image: return kIsFlexible | kIsCommitted;
    case RangeKind::Pool: return uint8_t(kIsPooled | (r.has(kCommitted) ? kIsCommitted : 0));
    default: return 0;
    }
}
// What two of the questions have in common: the whole mapping, not cut by type.
bool find_mapping(uint64_t address, Range& r) {
    adopt_images();
    const Range stack = own_stack();
    const bool by_block = sdk_version() >= 0x10000000;
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (!find(b, stack, address, false, r)) return false;
    if (r.kind == RangeKind::Pool && !by_block) {      // the whole pool, and what a pool may do. Since 10.00 its blocks
        r.address -= r.offset;
        r.bytes = b.pools.at(r.object).size() * kBlock;
        r.protection = kReads | kWrites;
    }
    return true;
}

}  // namespace

int32_t sceKernelVirtualQuery(uint64_t address, int32_t flags, VirtualQueryInfo* info, uint64_t info_bytes) {
    if (!info) return kernel_error(kEFAULT);
    if (info_bytes < sizeof *info) return kernel_error(kEINVAL);
    adopt_images();
    const Range stack = own_stack();
    Range r;
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        if (!find(b, stack, address, flags & 1, r)) return kernel_error(kEACCES);
        cut_to_type(b, address, r);
    }
    VirtualQueryInfo out{};
    out.start = r.address;
    out.end = r.end();
    out.offset = r.kind == RangeKind::Direct || r.kind == RangeKind::Pool ? r.offset : 0;
    out.protection = static_cast<int32_t>(r.protection);
    out.memory_type = r.memory_type;
    out.bits = bits_of(r);
    std::memcpy(out.name, r.name.data(), std::min(r.name.size(), sizeof out.name - 1));
    std::memcpy(info, &out, sizeof out);
    return 0;
}
int32_t sceKernelQueryMemoryProtection(uint64_t address, uint64_t* start, uint64_t* end, uint32_t* protection) {
    Range r;
    if (address > kGpuAddressLimit) return kernel_error(kEINVAL);
    if (!find_mapping(address, r)) return kernel_error(kEACCES);
    if (start) *start = r.address;
    if (end) *end = r.end();
    if (protection) *protection = r.protection;
    return 0;
}
int32_t sceKernelIsStack(uint64_t address, uint64_t* start, uint64_t* end) {
    Range r;
    if (address > kGpuAddressLimit) return kernel_error(kEINVAL);
    if (!find_mapping(address, r)) return kernel_error(kEACCES);
    const bool stack = r.kind == RangeKind::Stack;
    if (start) *start = stack ? r.address : 0;
    if (end) *end = stack ? r.end() : 0;
    return 0;
}

int32_t sceKernelSetVirtualRangeName(uint64_t address, uint64_t bytes, const char* name) {
    if (const int32_t error = check_name(name)) return kernel_error(error);
    uint64_t first = 0, end = 0;
    if (!pages_of(address, bytes, first, end)) return kernel_error(kEINVAL);
    adopt_images();
    Books& b = books();
    std::lock_guard lock(b.mutex);
    b.ranges.change(first, end, [name](Range& r) { r.name = name; });
    return 0;
}
int32_t sceKernelClearVirtualRangeName(uint64_t address, uint64_t bytes) { return sceKernelSetVirtualRangeName(address, bytes, ""); }

// The console has a fixed number of page tables, each for 2 MiB, and titles with very scattered mappings watch that they do not run out. This host's are its own business; the
// numbers are those of a console with 8192 for each processor whose tables are where the title has mapped something.
int32_t sceKernelGetPageTableStats(int32_t* cpu_total, int32_t* cpu_available, int32_t* gpu_total, int32_t* gpu_available) {
    constexpr int32_t kTables = 8192;
    int32_t used[2] = {};
    uint64_t next[2] = {};                                              // the first table that is not counted yet
    adopt_images();
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        for (const auto& [address, r] : b.ranges.all()) {
            if (r.kind == RangeKind::Reserved || (r.kind == RangeKind::Pool && !r.has(kCommitted))) continue;
            for (int gpu = 0; gpu < 2; ++gpu) {
                if (gpu && !(r.protection & (kGpuRead | kGpuWrite))) continue;
                const uint64_t first = std::max(address / kPoolUnit, next[gpu]), end = (r.end() + kPoolUnit - 1) / kPoolUnit;
                if (first >= end) continue;
                used[gpu] += static_cast<int32_t>(end - first);
                next[gpu] = end;
            }
        }
    }
    if (cpu_total) *cpu_total = kTables;
    if (cpu_available) *cpu_available = std::max(kTables - used[0], 0);
    if (gpu_total) *gpu_total = kTables;
    if (gpu_available) *gpu_available = std::max(kTables - used[1], 0);
    return 0;
}

}  // namespace nue::legacy::ps4::system::memory

// ---------------------------------------------------------------------------------------------------- for the other parts (memory.hpp)
namespace nue::legacy::ps4::system {

using namespace memory;

void note_range(uint64_t address, uint64_t bytes, RangeKind kind, uint32_t protection, const char* name) {
    uint64_t first = 0, end = 0;
    if (!bytes || !pages_of(address, bytes, first, end)) return;
    Range r;
    r.address = first;
    r.bytes = end - first;
    r.kind = kind;
    r.protection = protection;
    r.traits = kForeign;
    if (name) r.name = std::string(name).substr(0, kNameBytes - 1);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    r.object = ++b.last_object;
    b.ranges.set(std::move(r));
}
void forget_range(uint64_t address, uint64_t bytes) {
    uint64_t first = 0, end = 0;
    if (!bytes || !pages_of(address, bytes, first, end)) return;
    Books& b = books();
    std::lock_guard lock(b.mutex);
    for (const Range& r : b.ranges.parts(first, end)) if (r.has(kForeign)) b.ranges.erase(r.address, r.end());      // what the title has mapped over it since is the title's
}
bool find_range(uint64_t address, bool or_next, RangeInfo& out) {
    adopt_images();
    const Range stack = own_stack();
    Books& b = books();
    std::lock_guard lock(b.mutex);
    Range r;
    if (!find(b, stack, address, or_next, r)) return false;
    cut_to_type(b, address, r);
    out.address = r.address;
    out.bytes = r.bytes;
    out.kind = r.kind;
    out.protection = r.protection;
    out.memory_type = r.memory_type;
    out.physical = r.kind == RangeKind::Direct ? r.offset : 0;
    out.name = r.name;
    return true;
}

}  // namespace nue::legacy::ps4::system
