#include "virtual_memory.hpp"

#include "mm/mm.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace nue::legacy::xbox::system {
namespace {
constexpr uint32_t kKnown = kMemCommit | kMemReserve | kMemTopDown | kMemReset | kMemNoZero;
constexpr uint32_t kHighestEnd = 0x7FFEFFFF;                        // what the console compares with; the last 64 KiB below the kernel's half are never given out
constexpr uint32_t kExecutable = kPageExecute | kPageExecuteRead | kPageExecuteReadWrite;
uint32_t down(uint32_t v) { return v & ~(kPage - 1); }
uint32_t up(uint32_t v) { return down(v + kPage - 1); }             // of sizes that were checked: no overflow
}  // namespace

void VirtualMemory::adopt_image() {
    const loader::Xbe& x = kernel_.bridge.image().xbe();
    if (has_image_ || !x.image_size) return;
    has_image_ = true;
    const uint32_t base = x.base & ~0xFFFFu, size = up(x.base - base + x.image_size);
    ranges_[base] = {size, kPageReadWrite};
    kernel_.memory().set_use(x.base, up(x.image_size), PageUse::Image);
    hint_ = std::max(hint_, base + size);
}

NtStatus VirtualMemory::allocate(uint32_t& base, uint32_t zero_bits, uint32_t& size, uint32_t type, uint32_t protection) {
    adopt_image();
    if (base >= kUserEnd || size == 0 || kUserEnd - base < size || zero_bits > 21) return kStatusInvalidParameter;
    if (type & ~kKnown || !(type & (kMemCommit | kMemReserve | kMemReset)) || (type & kMemReset && type != kMemReset)) return kStatusInvalidParameter;
    if (!mm::user_protection(protection)) return kStatusInvalidPageProtection;

    if (type != kMemReset && (type & kMemReserve || base == 0)) {   // without an address a commit reserves as well
        const uint32_t bytes = up(size);                            // what rounding the base down adds is not added here: the console's rule
        uint32_t at = base & ~0xFFFFu;
        if (base == 0) {
            uint32_t highest = kUserEnd - 1;
            if (zero_bits) {
                highest = 0xFFFFFFFFu >> zero_bits;
                if (highest > kHighestEnd) return kStatusInvalidParameter;
            }
            at = find_hole(bytes, highest, type & kMemTopDown);
            if (!at) return kStatusNoMemory;
        } else if (at < kUserBegin || kUserEnd - at < bytes || !is_free(at, bytes)) {
            return kStatusConflictingAddresses;
        }
        ranges_[at] = {bytes, protection};
        if (type & kMemCommit) {
            if (const NtStatus status = commit(at, bytes, protection); status < 0) {
                ranges_.erase(at);
                return status;
            }
        }
        hint_ = at + bytes;
        base = at;
        size = bytes;
        return kStatusSuccess;
    }

    // Inside a range that is there: every page the bytes touch
    const uint32_t at = down(base), bytes = up(base - at + size);
    const auto range = holding(at);
    if (range == ranges_.end() || range->first + range->second.size - at < bytes) return kStatusConflictingAddresses;
    if (type & kMemCommit) {
        if (const NtStatus status = commit(at, bytes, protection); status < 0) return status;
    }                                                               // MEM_RESET: there is no page file to spare
    base = at;
    size = bytes;
    return kStatusSuccess;
}

// Pages that are committed already keep what is in them and get the new protection. All or nothing.
NtStatus VirtualMemory::commit(uint32_t base, uint32_t size, uint32_t protection) {
    Memory& m = kernel_.memory();
    const uint32_t end = base + size, canonical = mm::user_protection(protection);
    std::vector<std::pair<uint32_t, uint32_t>> missing;             // runs of pages: address, bytes
    uint64_t bytes = 0;
    for (uint32_t at = base; at < end; at += kPage) {
        if (m.mapped(at)) continue;
        if (!missing.empty() && missing.back().first + missing.back().second == at) missing.back().second += kPage;
        else missing.push_back({at, kPage});
        bytes += kPage;
    }
    if (bytes / kPage > m.free_pages()) return kStatusNoMemory;
    const PageUse use = protection & kExecutable ? PageUse::Image : PageUse::User;      // the console counts code that a title makes with that of the executable
    for (size_t n = 0; n < missing.size(); ++n) {
        if (m.map(missing[n].first, missing[n].second, canonical, use)) continue;
        while (n-- > 0) m.unmap(missing[n].first, missing[n].second);                   // the host has no memory left
        return kStatusNoMemory;
    }
    if (bytes < size) m.protect(base, size, canonical);
    return kStatusSuccess;
}

uint32_t VirtualMemory::reserved_bytes() {
    adopt_image();
    uint32_t sum = 0;
    for (const auto& [base, r] : ranges_) sum += r.size;
    return sum;
}

}  // namespace nue::legacy::xbox::system
