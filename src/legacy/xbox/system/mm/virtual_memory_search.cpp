// Where a new range goes. The console searches from the place that was freed last, or behind the range that was made last, towards higher addresses; when nothing there is large
// enough, from that place down. So a block that a title frees and asks for again comes back at the same address.
#include "mm/mm.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::xbox::system {
namespace {
constexpr uint32_t kGranularity = 0x10000;
}

VirtualMemory::Ranges::iterator VirtualMemory::holding(uint32_t address) {
    auto r = ranges_.upper_bound(address);
    if (r == ranges_.begin()) return ranges_.end();
    --r;
    return address - r->first < r->second.size ? r : ranges_.end();
}
bool VirtualMemory::is_free(uint32_t base, uint32_t size) const {
    const auto next = ranges_.lower_bound(base);
    if (next != ranges_.end() && next->first - base < size) return false;
    if (next == ranges_.begin()) return true;
    const auto before = std::prev(next);
    return base - before->first >= before->second.size;
}

// `highest`: the last address the range may have. The holes come in the order of their addresses.
uint32_t VirtualMemory::find_hole(uint32_t size, uint32_t highest, bool top_down) const {
    uint32_t above = 0, below = 0, begin = kUserBegin;
    const auto consider = [&](uint32_t next) {                      // free from `begin` to `next`
        const uint32_t first = (begin + kGranularity - 1) & ~(kGranularity - 1), end = uint32_t(std::min<uint64_t>(next, uint64_t(highest) + 1));
        if (first >= end || end - first < size) return;
        if (top_down) above = (end - size) & ~(kGranularity - 1);   // the last one stays
        else if (next <= hint_) below = first;                      // the nearest one stays
        else if (!above) above = first;
    };
    for (const auto& [base, r] : ranges_) {
        consider(base);
        begin = base + r.size;
    }
    consider(kUserEnd);
    return above ? above : below;
}

}  // namespace nue::legacy::xbox::system
