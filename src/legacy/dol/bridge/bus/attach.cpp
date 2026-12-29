#include "bus/bus_impl.hpp"

#include <algorithm>

namespace nue::legacy::dol::bridge {

std::array<uint16_t, BusImpl::kCells>& BusImpl::divide(uint32_t page) {
    uint16_t& entry = pages_[page];
    if (!(entry & kDivided)) {
        cells_.emplace_back().fill(entry);
        entry = uint16_t(kDivided | (cells_.size() - 1));
    }
    return cells_[entry & ~kDivided];
}

void BusImpl::attach(uint32_t physical, uint32_t bytes, Device& device) {
    if (bytes == 0 || bytes > 0u - physical || ranges_.size() + 1 >= kShared) {
        DOL_BRIDGE_LOG(NUE_LOG_ERROR, "no device can be attached at %08x with %u bytes", physical, bytes);
        return;
    }
    ranges_.push_back({physical, bytes, &device});
    const auto number = uint16_t(ranges_.size());

    // What of it lies inside the table; the rest is found by search().
    const uint64_t begin = std::max<uint64_t>(physical, kFirst), end = std::min<uint64_t>(uint64_t(physical) + bytes, uint64_t(kFirst) + kBytes);
    for (uint64_t at = begin; at < end;) {
        const uint32_t offset = uint32_t(at - kFirst), page = offset / kPage;
        const uint64_t page_end = uint64_t(kFirst) + (page + 1) * uint64_t(kPage);
        if (offset % kPage == 0 && page_end <= end) {
            pages_[page] = number;                              // cells that divided it stay behind unused: attaching over them is rare
            at = page_end;
            continue;
        }
        const uint64_t cell_end = std::min<uint64_t>(end, uint64_t(kFirst) + (offset / kCell + 1) * uint64_t(kCell));
        divide(page)[offset % kPage / kCell] = cell_end - at == kCell ? number : kShared;
        at = cell_end;
    }
}

}  // namespace nue::legacy::dol::bridge
