// Which memory the renderer draws into.
#include "kelvin/front_end.hpp"

#include <algorithm>

namespace nue::legacy::xbox::gfx {
namespace {

SurfaceSpan span(const KelvinState& s, const KelvinState::Dma& memory, uint32_t offset, uint32_t pitch, uint32_t pixel) {
    const uint32_t format = s.get(kSurfaceFormat), type = format >> 8 & 15, samples = format >> 12 & 15;
    if (!pixel) return {};
    uint64_t bytes = 0;
    if (type == 2) {                                                // swizzled: a power of two both ways, no pitch
        bytes = uint64_t(pixel) << (format >> 16 & 0xFF) % 32 << (format >> 24) % 32;
    } else {
        const uint32_t lines = (s.get(kClipY) & 0xFFFF) + (s.get(kClipY) >> 16);
        bytes = uint64_t(pitch) * lines * (samples == 2 ? 2 : 1);  // two samples lie side by side in the pitch, four take two lines as well
    }
    const uint32_t base = (memory.base + offset) & 0x07FFFFFF;
    return {base, uint32_t(std::min<uint64_t>(bytes, 0x08000000 - base))};
}

}  // namespace

SurfaceSpan color_span(const KelvinState& s) {
    static constexpr uint8_t kBytes[16] = {0, 2, 2, 2, 4, 4, 4, 4, 4, 1, 2};
    return span(s, s.color, s.get(kColorOffset), s.get(kSurfacePitch) & 0xFFFF, kBytes[s.get(kSurfaceFormat) & 15]);
}
SurfaceSpan zeta_span(const KelvinState& s) {
    static constexpr uint8_t kBytes[16] = {0, 2, 4};
    return span(s, s.zeta, s.get(kZetaOffset), s.get(kSurfacePitch) >> 16, kBytes[s.get(kSurfaceFormat) >> 4 & 15]);
}

void FrontEnd::mark_drawn() {
    for (const SurfaceSpan& s : {color_span(state_), zeta_span(state_)}) if (s.bytes) drawn_.add(s.base, s.bytes);
}

void DrawnMemory::add(uint32_t base, uint32_t bytes) {
    Range r{base, base + bytes};
    for (const Range& l : last_) if (l.first <= r.first && r.end <= l.end) return;
    last_[1] = last_[0];
    last_[0] = r;
    // Everything the new range touches melts into it.
    auto from = std::find_if(ranges_.begin(), ranges_.end(), [&](const Range& o) { return o.end >= r.first; });
    auto to = from;
    for (; to != ranges_.end() && to->first <= r.end; ++to) { r.first = std::min(r.first, to->first); r.end = std::max(r.end, to->end); }
    ranges_.insert(ranges_.erase(from, to), r);
}

bool DrawnMemory::overlaps(uint32_t base, uint32_t bytes) const {
    for (const Range& r : ranges_) if (r.first < base + bytes && base < r.end) return true;
    return false;
}

}  // namespace nue::legacy::xbox::gfx
