// The POSIX calls: mmap and what undoes, protects, writes back and locks. Sizes are rounded to the console's pages of 16 KiB, as its kernel does.
#include "memory/books.hpp"
#include "memory/file_views.hpp"
#include "memory/functions.hpp"
#include "memory/limits.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <algorithm>

namespace nue::legacy::ps4::system::memory {
namespace {

int32_t posix(int32_t result) { return result ? posix_error(result - kernel_error(0)) : 0; }

int32_t map(uint64_t& address, uint64_t bytes, int32_t protection, int32_t flags, int32_t descriptor, int64_t offset) {
    uint32_t f = static_cast<uint32_t>(flags), p = static_cast<uint32_t>(protection) & kAllProtections;
    if (!bytes || (f & kMapSanitizer) || ((f & (kMapAnon | kMapVoid)) && (offset || descriptor != -1))) return kEINVAL;
    if (p & kCpuWrite) p |= kCpuRead;
    if (f & kMapStack) {
        if (!(p & kCpuWrite) || descriptor != -1) return kEINVAL;
        f |= kMapAnon;
        offset = 0;
    }
    const uint64_t inside = uint64_t(offset) & (kPage - 1);             // a file may be mapped from the middle of a page: the page is mapped, and the answer points into it
    if (offset < 0 || bytes > kGpuAddressLimit) return offset < 0 ? kEINVAL : kENOMEM;
    bytes = up(bytes + inside, kPage);
    if (f & kMapFixed) {
        address -= inside;
        if (!address || !whole(address)) return kEINVAL;
        if (const int32_t error = check_end(address, bytes)) return error;
    }
    const uint32_t shift = (f & kMapAlignment) >> 24;
    const uint64_t alignment = std::max(1ull << shift, static_cast<unsigned long long>(kPage));
    int32_t error = 0;
    make_way(f, address, bytes);
    if (f & kMapVoid) {
        Request q{f & kMapFixed ? address : up(std::min(address, kGpuAddressLimit), kPage), bytes, 0, f, alignment, "anon"};
        Books& b = books();
        std::lock_guard lock(b.mutex);
        error = map_nothing(b, q);
        address = q.address;
    } else if (f & kMapAnon) {
        error = map_flexible_as(&address, bytes, p, f, alignment, "anon", uint8_t(f & kMapSystem ? 0 : kCharged));
    } else {
        error = map_file(&address, bytes, p, f, alignment, descriptor, uint64_t(offset) - inside);
    }
    if (!error) address += inside;
    return error;
}

// EINVAL for a range that is nothing or wraps around, ENOMEM where nothing is mapped.
int32_t check_mapped(uint64_t address, uint64_t bytes) {
    uint64_t first = 0, end = 0;
    if (!address || !bytes || !pages_of(address, bytes, first, end)) return kEINVAL;
    adopt_images();
    Books& b = books();
    std::lock_guard lock(b.mutex);
    uint64_t at = first;
    // Other parts have memory in the window too, which the books may not know: a hole counts only where the bridge would give the addresses to anybody.
    const auto hole = [&](uint64_t from, uint64_t to) { return from < to && range_is_free(from, kPage); };
    for (const Range& r : b.ranges.parts(first, end)) { if (hole(at, r.address)) return kENOMEM; at = r.end(); }
    return hole(at, end) ? kENOMEM : 0;
}

}  // namespace

int32_t sceKernelMmap(uint64_t address, uint64_t bytes, int32_t protection, int32_t flags, int32_t descriptor, int64_t offset, uint64_t* out) {
    if (!out) return kernel_error(kEFAULT);
    if (const int32_t error = map(address, bytes, protection, flags, descriptor, offset)) return kernel_error(error);
    *out = address;
    return 0;
}
uint64_t mmap(uint64_t address, uint64_t bytes, int32_t protection, int32_t flags, int32_t descriptor, int64_t offset) {
    if (const int32_t error = map(address, bytes, protection, flags, descriptor, offset)) return static_cast<uint64_t>(int64_t(posix_error(error)));
    return address;
}

int32_t sceKernelMunmap(uint64_t address, uint64_t bytes) {
    uint64_t first = 0, end = 0;
    if (!bytes || !pages_of(address, bytes, first, end)) return kernel_error(kEINVAL);
    write_views(first, end);
    adopt_images();
    int32_t error = 0;
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        error = unmap(b, first, end);
    }
    close_views();
    return answer(error);
}
int32_t sceKernelMprotect(uint64_t address, uint64_t bytes, int32_t protection) {
    uint64_t first = 0, end = 0;
    if (!pages_of(address, bytes, first, end)) return kernel_error(kEINVAL);
    adopt_images();
    if (static_cast<uint32_t>(protection) & kWrites) views_may_change(first, end);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    return answer(protect(b, first, end, static_cast<uint32_t>(protection)));
}
int32_t sceKernelMtypeprotect(uint64_t address, uint64_t bytes, int32_t memory_type, int32_t protection) {
    uint64_t first = 0, end = 0;
    const uint32_t p = static_cast<uint32_t>(protection);
    if (memory_type < 0 || memory_type > kLastType || (p & ~kAllProtections) || !pages_of(address, bytes, first, end)) return kernel_error(kEINVAL);
    adopt_images();
    Books& b = books();
    std::lock_guard lock(b.mutex);
    return answer(protect_type(b, first, end, memory_type, p));
}

int32_t sceKernelMsync(uint64_t address, uint64_t bytes, int32_t flags) {
    constexpr int32_t kAsync = 1, kInvalidate = 2;
    if (!whole(address) || (flags & (kAsync | kInvalidate)) == (kAsync | kInvalidate)) return kernel_error(kEINVAL);
    if (!bytes) {                                                       // the whole mapping
        uint64_t end = 0;
        if (const int32_t error = sceKernelQueryMemoryProtection(address, &address, &end, nullptr)) return error == kernel_error(kEACCES) ? kernel_error(kENOMEM) : error;
        bytes = end - address;
    }
    if (const int32_t error = check_mapped(address, bytes)) return kernel_error(error);
    write_views(address, up(address + bytes, kPage));
    return 0;
}
// Memory of the title is never written out to make room, as far as the title can tell: to lock it is to look whether it is there.
int32_t sceKernelMlock(uint64_t address, uint64_t bytes) { return answer(check_mapped(address, bytes)); }
int32_t sceKernelMunlock(uint64_t address, uint64_t bytes) { return answer(check_mapped(address, bytes)); }
int32_t sceKernelMlockall(int32_t flags) { return flags < 1 || flags > 3 ? kernel_error(kEINVAL) : 0; }      // MCL_CURRENT 1, MCL_FUTURE 2
int32_t sceKernelMunlockall() { return 0; }

int32_t munmap(uint64_t address, uint64_t bytes) { return posix(sceKernelMunmap(address, bytes)); }
int32_t mprotect(uint64_t address, uint64_t bytes, int32_t protection) { return posix(sceKernelMprotect(address, bytes, protection)); }
int32_t msync(uint64_t address, uint64_t bytes, int32_t flags) { return posix(sceKernelMsync(address, bytes, flags)); }
int32_t mlock(uint64_t address, uint64_t bytes) { return posix(sceKernelMlock(address, bytes)); }
int32_t munlock(uint64_t address, uint64_t bytes) { return posix(sceKernelMunlock(address, bytes)); }
int32_t mlockall(int32_t flags) { return posix(sceKernelMlockall(flags)); }
int32_t munlockall() { return 0; }

// Advice, and nothing a title can see comes of it: even MADV_FREE only allows the system to forget the pages.
int32_t madvise(uint64_t address, uint64_t bytes, int32_t advice) {
    uint64_t first = 0, end = 0;
    constexpr int32_t kLastAdvice = 10;                                 // MADV_PROTECT
    return advice < 0 || advice > kLastAdvice || !pages_of(address, bytes, first, end) ? posix_error(kEINVAL) : 0;
}
int32_t getpagesize() { return static_cast<int32_t>(kPage); }

}  // namespace nue::legacy::ps4::system::memory
