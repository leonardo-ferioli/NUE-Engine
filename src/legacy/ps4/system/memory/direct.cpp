// Direct memory: allocated by physical address, mapped where the title wants it.
#include "memory/books.hpp"
#include "memory/functions.hpp"
#include "memory/limits.hpp"

#include <algorithm>

namespace nue::legacy::ps4::system::memory {
namespace {

bool good_type(int32_t type) { return type >= 0 && type <= kLastType; }

int32_t release(int64_t start, uint64_t bytes, bool all_of_it) {
    if (start < 0 || static_cast<int64_t>(bytes) < 0 || !whole(uint64_t(start)) || !whole(bytes)) return kEINVAL;
    const uint64_t first = uint64_t(start);
    if (first >= kDirectEnd || !bytes) return 0;
    const uint64_t end = first + std::min(bytes, kDirectEnd - first);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (all_of_it && !b.direct.covers(first, end)) return kENOENT;
    return release_direct(b, first, end);
}

// Since 2.50.
int32_t map(uint64_t* address, uint64_t bytes, int32_t memory_type, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    if (!address) return kEFAULT;
    if (!bytes || !whole(bytes) || !whole(uint64_t(physical)) || !whole(*address) || !good_alignment(alignment)) return kEINVAL;
    uint32_t f = static_cast<uint32_t>(flags);
    if (f & ~uint32_t(kMapFixed | kMapNoOverwrite | kMapNoCoalesce | kMapAlignment)) return kEINVAL;       // the sanitizer's is for its own programs
    const uint32_t sdk = sdk_version(), p = static_cast<uint32_t>(protection) & (sdk >= 0x03000000 ? ~0u : 0xFFu);           // it used to be a byte
    if ((p & ~uint32_t(kReads | kWrites)) || memory_type < kTypeAsItIs || memory_type > kLastType) return kEINVAL;
    if ((f & kMapFixed) && !*address) return kEINVAL;
    if (physical < 0 || uint64_t(physical) >= kDirectEnd || bytes > ~0ull - uint64_t(physical)) return kEINVAL;
    if (f & kMapFixed) if (const int32_t error = check_end(*address, bytes)) return error;
    make_way(f, *address, bytes);
    Request q{*address, bytes, p, f, std::max(alignment, kPage), name};
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (const int32_t error = map_direct(b, q, uint64_t(physical), memory_type)) return error;
    *address = q.address;
    return 0;
}

// Before 2.50: a mapping of the device, with the flags and protections of mmap.
int32_t map_as_before(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    if (!address) return kEFAULT;
    uint32_t f = static_cast<uint32_t>(flags), p = static_cast<uint32_t>(protection);
    if ((f & ~uint32_t(kMapFixed | kMapNoOverwrite | kMapNoCoalesce | kMapStack | kMapSanitizer)) || (p & ~kAllProtections)) return kEINVAL;
    if (!whole(*address | alignment | uint64_t(physical) | bytes) || !good_alignment(alignment)) return kEINVAL;
    if (const int32_t error = check_fixed(*address, f)) return error;
    if ((f & kMapSanitizer) || !bytes || physical < 0 || uint64_t(physical) >= kDirectEnd || bytes > ~0ull - uint64_t(physical)) return kEINVAL;
    if (f & kMapFixed) if (const int32_t error = check_end(*address, bytes)) return error;
    if (p & kCpuWrite) p |= kCpuRead;
    make_way(f, *address, bytes);
    Request q{*address, bytes, p, f & ~uint32_t(kMapStack), std::max(alignment, kPage), name};
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (const int32_t error = map_direct(b, q, uint64_t(physical), kTypeAsItIs)) return error;
    *address = q.address;
    return 0;
}
int32_t map_by_edition(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    if (sdk_version() >= 0x02500000 && !(static_cast<uint32_t>(flags) & kMapStack)) return map(address, bytes, kTypeAsItIs, protection, flags, physical, alignment, name);
    return map_as_before(address, bytes, protection, flags, physical, alignment, name);
}
// The console maps first and names then: with a bad name the mapping stays, and the answer is the name's error.
template <class F> int32_t map_and_name(F&& mapping, const char* name) {
    const int32_t bad_name = check_name(name), error = mapping(bad_name ? "anon" : name);
    return answer(error ? error : bad_name);
}

}  // namespace

uint64_t sceKernelGetDirectMemorySize() { return limits().direct; }

int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, uint64_t bytes, uint64_t alignment, int32_t memory_type, int64_t* out) {
    if (!out) return kernel_error(kEFAULT);
    if (from < 0 || to < 0 || static_cast<int64_t>(bytes) < 1 || !good_type(memory_type) || (alignment && !power_of_two(alignment)) || static_cast<int64_t>(alignment) < 0 || !whole(alignment) ||
        !whole(bytes))
        return kernel_error(kEINVAL);
    const uint64_t end = std::min(uint64_t(to), limits().direct);
    if (uint64_t(from) >= end) return kernel_error(kEAGAIN);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    const uint64_t at = b.direct.allocate(uint64_t(from), end, bytes, std::max(alignment, kPage), memory_type);
    if (at == kNowhere) return kernel_error(kEAGAIN);
    *out = static_cast<int64_t>(at);
    return 0;
}
int32_t sceKernelAllocateMainDirectMemory(uint64_t bytes, uint64_t alignment, int32_t memory_type, int64_t* out) {
    return sceKernelAllocateDirectMemory(0, static_cast<int64_t>(limits().direct), bytes, alignment, memory_type, out);
}
int32_t sceKernelReleaseDirectMemory(int64_t start, uint64_t bytes) { return answer(release(start, bytes, false)); }
int32_t sceKernelCheckedReleaseDirectMemory(int64_t start, uint64_t bytes) { return answer(release(start, bytes, true)); }

int32_t sceKernelAvailableDirectMemorySize(int64_t from, int64_t to, uint64_t alignment, int64_t* out_start, uint64_t* out_bytes) {
    if (alignment && !power_of_two(alignment)) return kernel_error(kEINVAL);
    const uint64_t first = from < 0 ? 0 : uint64_t(from), end = to < 0 ? 0 : std::min(uint64_t(to), limits().direct);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    const DirectRange gap = b.direct.largest_gap(std::min(first, kDirectEnd), end, std::max(alignment, kPage));
    if (gap.start == gap.end) return kernel_error(kENOMEM);
    if (out_start) *out_start = static_cast<int64_t>(gap.start);
    if (out_bytes) *out_bytes = gap.end - gap.start;
    return 0;
}

int32_t sceKernelDirectMemoryQuery(int64_t offset, int32_t flags, DirectQueryInfo* info, uint64_t info_bytes) {
    if (offset < 0 || !info || info_bytes != sizeof *info) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    DirectRange r;
    if (!b.direct.find(uint64_t(offset), flags & 1, r)) return kernel_error(kEACCES);
    *info = {r.start, r.end, r.type};
    return 0;
}
int32_t sceKernelGetDirectMemoryType(int64_t offset, int32_t* memory_type, int64_t* start, int64_t* end) {
    if (offset < 0) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    DirectRange r;
    if (!b.direct.find(uint64_t(offset), false, r)) return kernel_error(kENOENT);
    if (memory_type) *memory_type = r.type;
    if (start) *start = static_cast<int64_t>(r.start);
    if (end) *end = static_cast<int64_t>(r.end);
    return 0;
}
int32_t sceKernelSetDirectMemoryType(int64_t offset, uint64_t bytes, int32_t memory_type) {
    if (offset < 0 || !whole(uint64_t(offset)) || !whole(bytes) || !good_type(memory_type) || bytes > ~0ull - uint64_t(offset)) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    DirectRange r;
    if (!b.direct.find(uint64_t(offset), false, r)) return kernel_error(kEINVAL);
    b.direct.set_type(uint64_t(offset), uint64_t(offset) + bytes, memory_type);
    return 0;
}

int32_t sceKernelMapDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment) {
    return answer(map_by_edition(address, bytes, protection, flags, physical, alignment, "anon"));
}
int32_t sceKernelMapNamedDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    return map_and_name([&](const char* n) { return map_by_edition(address, bytes, protection, flags, physical, alignment, n); }, name);
}
int32_t sceKernelMapDirectMemory2(uint64_t* address, uint64_t bytes, int32_t memory_type, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment) {
    return answer(map(address, bytes, memory_type, protection, flags, physical, alignment, "anon"));
}
// `pool`: 1 is the title's; the others are the system's, and have the way of mapping from before 2.50 still.
int32_t sceKernelInternalMapDirectMemory(int32_t pool, uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment) {
    if (pool < 0 || pool > 2) return kernel_error(kEINVAL);
    return answer((pool == 1 ? map_by_edition : map_as_before)(address, bytes, protection, flags, physical, alignment, "anon"));
}
int32_t sceKernelInternalMapNamedDirectMemory(int32_t pool, uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    if (pool < 0 || pool > 2) return kernel_error(kEINVAL);
    return map_and_name([&](const char* n) { return (pool == 1 ? map_by_edition : map_as_before)(address, bytes, protection, flags, physical, alignment, n); }, name);
}
// What libkernel_pre250mmap has under the same names, for the programs of that time.
int32_t pre250_sceKernelMapDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment) {
    return answer(map_as_before(address, bytes, protection, flags, physical, alignment, "anon"));
}
int32_t pre250_sceKernelMapNamedDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name) {
    return map_and_name([&](const char* n) { return map_as_before(address, bytes, protection, flags, physical, alignment, n); }, name);
}

// The console refuses to show direct memory twice until one of these is called. Here it may always be shown twice, where the host can.
int32_t sceKernelEnableDmemAliasing() { return 0; }
int32_t sceKernelEnableDmemAliasing2() { return 0; }

}  // namespace nue::legacy::ps4::system::memory
