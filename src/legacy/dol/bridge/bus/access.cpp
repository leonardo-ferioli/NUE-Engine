#include "bus/bus_impl.hpp"

namespace nue::legacy::dol::bridge {
namespace {
uint32_t cut(uint32_t value, uint32_t bytes) { return bytes >= 4 ? value : value & ((1u << (8 * bytes)) - 1); }
}  // namespace

const BusImpl::Range* BusImpl::search(uint32_t physical) const {
    for (size_t n = ranges_.size(); n-- > 0;)
        if (physical - ranges_[n].first < ranges_[n].bytes) return &ranges_[n];
    return nullptr;
}

const BusImpl::Range* BusImpl::find(uint32_t physical) const {
    const uint32_t offset = physical - kFirst;
    if (offset >= kBytes) return search(physical);
    uint16_t entry = pages_[offset / kPage];
    if (entry & kDivided) entry = cells_[entry & ~kDivided][offset % kPage / kCell];
    if (entry == kNobody) return nullptr;
    return entry == kShared ? search(physical) : &ranges_[entry - 1];
}

uint32_t BusImpl::read(uint32_t physical, uint32_t bytes) {
    if (const Range* r = find(physical)) return cut(r->device->read(physical - r->first, bytes), bytes);
    nobody("read", physical, bytes);
    return 0;
}

void BusImpl::write(uint32_t physical, uint32_t value, uint32_t bytes) {
    if (const Range* r = find(physical)) return r->device->write(physical - r->first, cut(value, bytes), bytes);
    nobody("written", physical, bytes);
}

void BusImpl::nobody(const char* what, uint32_t physical, uint32_t bytes) {
    if (seen_.first(physical)) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the register at %08x has no device behind it (%u bytes %s)", physical, bytes, what);
}

}  // namespace nue::legacy::dol::bridge
