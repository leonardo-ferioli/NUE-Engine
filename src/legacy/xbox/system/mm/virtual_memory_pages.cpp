#include "mm/mm.hpp"

namespace nue::legacy::xbox::system {
namespace {
constexpr uint32_t kHighestEnd = 0x7FFEFFFF;
uint32_t down(uint32_t v) { return v & ~(kPage - 1); }
uint32_t up(uint32_t v) { return down(v + kPage - 1); }
}  // namespace

// Unlike Windows, a release takes a size and an address in the middle of a range: that part goes, and what lies before and behind it stays reserved, as ranges of their own.
NtStatus VirtualMemory::free(uint32_t& base, uint32_t& size, uint32_t type) {
    adopt_image();
    if ((type != kMemDecommit && type != kMemRelease) || base > kHighestEnd || kHighestEnd - base < size) return kStatusInvalidParameter;
    const uint32_t at = down(base);
    const auto range = holding(at);
    if (range == ranges_.end()) return kStatusMemoryNotAllocated;
    const uint32_t begin = range->first, end = begin + range->second.size;
    uint32_t bytes = up(base - at + size);
    if (size == 0) {                                                // all of it, and then the address must be the first one
        if (at != begin) return kStatusFreeVmNotAtBase;
        bytes = end - begin;
    }
    if (end - at < bytes) return kStatusUnableToFreeVm;

    kernel_.memory().unmap(at, bytes);
    if (type == kMemRelease) {
        const uint32_t protection = range->second.protection;
        if (at == begin) ranges_.erase(range);
        else range->second.size = at - begin;
        if (at + bytes < end) ranges_[at + bytes] = {end - at - bytes, protection};
        hint_ = at;
    }
    base = at;
    size = bytes;
    return kStatusSuccess;
}

NtStatus VirtualMemory::protect(uint32_t& base, uint32_t& size, uint32_t protection, uint32_t& old) {
    adopt_image();
    if (base >= kUserEnd || size == 0 || kUserEnd - base < size) return kStatusInvalidParameter;
    const uint32_t canonical = mm::user_protection(protection);
    if (!canonical) return kStatusInvalidPageProtection;
    Memory& m = kernel_.memory();
    const uint32_t at = down(base), bytes = up(base - at + size);
    const auto range = holding(at);
    if (range == ranges_.end() || range->first + range->second.size - at < bytes) return kStatusConflictingAddresses;
    if (!m.mapped(at, bytes)) return kStatusNotCommitted;
    old = m.protection(at);                                         // of the first page
    m.protect(at, bytes, canonical);
    base = at;
    size = bytes;
    return kStatusSuccess;
}

NtStatus VirtualMemory::query(uint32_t address, MemoryInformation& out) {
    adopt_image();
    if (address >= kUserEnd) return kStatusInvalidParameter;
    const uint32_t at = down(address);
    const auto range = holding(at);
    if (range == ranges_.end()) {                                   // up to the next range. The first 64 KiB are free and never given out: a region of their own
        const auto next = ranges_.upper_bound(at);
        const uint32_t end = at < kUserBegin ? kUserBegin : next != ranges_.end() ? next->first : kUserEnd;
        out = {at, 0, 0, end - at, kMemFree, kPageNoAccess, 0};
        return kStatusSuccess;
    }
    const Memory& m = kernel_.memory();
    const uint32_t end = range->first + range->second.size, protection = m.protection(at);             // 0: reserved, without a page
    uint32_t next = at + kPage;
    while (next < end && m.protection(next) == protection) next += kPage;
    out = {at, range->first, range->second.protection, next - at, protection ? uint32_t(kMemCommit) : uint32_t(kMemReserve), protection, kMemPrivate};
    return kStatusSuccess;
}

}  // namespace nue::legacy::xbox::system
