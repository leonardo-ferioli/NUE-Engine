// Flexible memory (private pages, out of a budget) and address space without memory. Also what several files of this folder check of a title's arguments.
#include "memory/books.hpp"
#include "memory/functions.hpp"
#include "memory/limits.hpp"

#include <algorithm>

namespace nue::legacy::ps4::system::memory {

int32_t check_name(const char* name) {
    if (!name) return kEFAULT;
    for (size_t i = 0; i < kNameBytes; ++i) if (!name[i]) return 0;
    return kENAMETOOLONG;
}
bool pages_of(uint64_t address, uint64_t bytes, uint64_t& first, uint64_t& end) {
    first = down(address, kPage);
    if (bytes > ~0ull - address || address + bytes > ~0ull - kPage) return false;
    end = up(address + bytes, kPage);
    return true;
}
int32_t check_fixed(uint64_t address, uint32_t& flags) {
    if (!(flags & kMapFixed) || address) return 0;
    if (sdk_version() >= 0x01700000) return kEINVAL;
    flags &= ~uint32_t(kMapFixed);
    return 0;
}
int32_t check_end(uint64_t address, uint64_t bytes) {
    if (bytes > ~0ull - address) return kEINVAL;
    return address + bytes > kUserAreaEnd && sdk_version() >= 0x03000000 ? kEINVAL : 0;           // before that the console had higher ones too; no window here does, and that is ENOMEM
}
bool good_alignment(uint64_t alignment) { return !alignment || (power_of_two(alignment) && alignment >= kPage && alignment <= (1ull << 30)); }

int32_t map_flexible_as(uint64_t* address, uint64_t bytes, uint32_t protection, uint32_t flags, uint64_t alignment, const char* name, uint8_t traits) {
    if (flags & kMapFixed) {
        if (!whole(*address)) return kEINVAL;
        if (const int32_t error = check_end(*address, bytes)) return error;
    }
    if (protection & kCpuWrite) protection |= kCpuRead;
    make_way(flags, *address, bytes);
    Request q{flags & kMapFixed ? *address : *address > ~0ull - kPage ? 0 : up(*address, kPage), bytes, protection, flags, alignment, name};
    q.over_budget = sdk_version() >= 0x03500000 ? kENOMEM : kEINVAL;
    const uint64_t budget = limits().flexible;
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (const int32_t error = map_flexible(b, q, budget, traits)) return error;
    *address = q.address;
    return 0;
}

namespace {

int32_t check_flexible(const uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags) {
    if (!address) return kEFAULT;
    const uint32_t f = static_cast<uint32_t>(flags), p = static_cast<uint32_t>(protection);
    return !bytes || !whole(bytes) || (f & ~uint32_t(kMapFixed | kMapNoOverwrite | kMapNoCoalesce)) || (p & ~kAllProtections) ? kEINVAL : 0;
}

struct Aperture { uint64_t address = 0, bytes = 0; };
Aperture g_apertures[3];                                                // under Books::mutex

}  // namespace

int32_t sceKernelMapNamedFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, const char* name) {
    if (const int32_t error = check_flexible(address, bytes, protection, flags)) return kernel_error(error);
    if (const int32_t error = check_name(name)) return kernel_error(error);
    uint32_t f = static_cast<uint32_t>(flags);
    if (const int32_t error = check_fixed(*address, f)) return kernel_error(error);
    return answer(map_flexible_as(address, bytes, static_cast<uint32_t>(protection), f, kPage, name, kCharged));
}
int32_t sceKernelMapFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags) {
    return sceKernelMapNamedFlexibleMemory(address, bytes, protection, flags, "anon");
}
int32_t sceKernelMapNamedSystemFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, const char* name) {       // out of the system's part, not the title's
    if (const int32_t error = check_flexible(address, bytes, protection, flags)) return kernel_error(error);
    uint32_t f = static_cast<uint32_t>(flags);
    if (const int32_t error = check_fixed(*address, f)) return kernel_error(error);
    if (const int32_t error = check_name(name)) return kernel_error(error);
    uint64_t at = *address ? *address : kFirstSystemPlace;
    if (const int32_t error = map_flexible_as(&at, bytes, static_cast<uint32_t>(protection), f, kPage, name, 0)) return kernel_error(error);
    *address = at;
    return 0;
}

// The pages lose what they hold and stay mapped: the next read finds zeros.
int32_t sceKernelReleaseFlexibleMemory(uint64_t address, uint64_t bytes) {
    if (!address || !bytes || !whole(address) || !whole(bytes) || bytes > ~0ull - address) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    for (const Range& r : b.ranges.parts(address, address + bytes)) {
        if ((r.kind != RangeKind::Flexible && r.kind != RangeKind::Stack) || r.has(kForeign) || r.has(kFileView)) continue;
        if (!decommit_pages(r.address, r.bytes)) return kernel_error(kENOMEM);
        if (commit_pages(r.address, r.bytes, r.protection)) continue;
        release_range(r.address, r.bytes);                              // the host gives no memory any more: the bridge has said so
        b.ranges.erase(r.address, r.end());
        return kernel_error(kENOMEM);
    }
    return 0;
}

int32_t sceKernelConfiguredFlexibleMemorySize(uint64_t* out) {
    if (!out) return kernel_error(kEINVAL);
    *out = limits().flexible;
    return 0;
}
int32_t sceKernelAvailableFlexibleMemorySize(uint64_t* out) {
    if (!out) return kernel_error(kEINVAL);
    const uint64_t budget = limits().flexible;
    Books& b = books();
    std::lock_guard lock(b.mutex);
    *out = budget - std::min(budget, b.ranges.charged());
    return 0;
}

int32_t sceKernelReserveVirtualRange(uint64_t* address, uint64_t bytes, int32_t flags, uint64_t alignment) {
    if (!address) return kernel_error(kEFAULT);
    uint32_t f = static_cast<uint32_t>(flags);
    if (!whole(*address) || !bytes || !whole(bytes) || (f & ~uint32_t(kMapFixed | kMapNoOverwrite | kMapNoCoalesce)) || !good_alignment(alignment)) return kernel_error(kEINVAL);
    if (const int32_t error = check_fixed(*address, f)) return kernel_error(error);
    if (f & kMapFixed) if (const int32_t error = check_end(*address, bytes)) return kernel_error(error);
    make_way(f, *address, bytes);
    Request q{*address, bytes, 0, f, std::max(alignment, kPage), "anon"};
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (const int32_t error = map_nothing(b, q)) return kernel_error(error);
    *address = q.address;
    return 0;
}

// Ranges of addresses where the GPU may meet pages that are not there ("partially resident textures"): kept and told. The renderer looks at the pages themselves.
int32_t sceKernelSetPrtAperture(int32_t id, uint64_t address, uint64_t bytes) {
    if (id < 0 || id >= 3 || !whole(address) || !whole(bytes) || address < kUserArea || address >= kUserAreaEnd || bytes > kUserAreaEnd - address) return kernel_error(kEINVAL);
    std::lock_guard lock(books().mutex);
    g_apertures[id] = {address, bytes};
    return 0;
}
int32_t sceKernelGetPrtAperture(int32_t id, uint64_t* address, uint64_t* bytes) {
    if (id < 0 || id >= 3) return kernel_error(kEINVAL);
    std::lock_guard lock(books().mutex);
    if (address) *address = g_apertures[id].address;
    if (bytes) *bytes = g_apertures[id].bytes;
    return 0;
}

}  // namespace nue::legacy::ps4::system::memory
