// Formats and the layout of subresources in memory.
#include "nue_legacy/d3d11x/types.hpp"
#include <algorithm>
#include <bit>

namespace nue::d3d11x {

FormatInfo format_info(Format f) {
    const uint32_t v = uint32_t(f);
    const auto in = [&](uint32_t a, uint32_t b) { return v >= a && v <= b; };
    FormatInfo i;
    if (in(1, 4)) i.bytes = 16;
    else if (in(5, 8)) i.bytes = 12;
    else if (in(9, 22)) i.bytes = 8;
    else if (in(23, 47) || in(67, 69) || in(87, 93)) i.bytes = 4;
    else if (in(48, 59) || v == 85 || v == 86 || v == 115) i.bytes = 2;
    else if (in(60, 65)) i.bytes = 1;
    else if (in(70, 72) || in(79, 81)) { i.bytes = 8; i.block = 4; }                    // BC1, BC4
    else if (in(73, 78) || in(82, 84) || in(94, 99)) { i.bytes = 16; i.block = 4; }     // BC2, BC3, BC5, BC6H, BC7
    i.depth = v == 20 || v == 40 || v == 45 || v == 55;
    i.stencil = v == 20 || v == 45;
    switch (v) {
        case 1: case 5: case 9: case 15: case 19: case 23: case 27: case 33: case 39: case 44: case 48: case 53: case 60: case 70: case 73: case 76: case 79: case 82: case 90:
        case 92: case 94: case 97: i.typeless = true; break;
        default: break;
    }
    return i;
}

uint32_t mip_count(const ResourceDesc& d) {
    if (d.kind == ResourceKind::Buffer) return 1;
    if (d.mips) return d.mips;
    return uint32_t(std::bit_width(std::max({1u, d.width, d.kind == ResourceKind::Texture1D ? 1u : d.height, d.kind == ResourceKind::Texture3D ? d.depth : 1u})));
}
uint32_t subresource_count(const ResourceDesc& d) { return d.kind == ResourceKind::Buffer ? 1 : mip_count(d) * std::max(1u, d.layers); }

SubresourceLayout subresource_layout(const ResourceDesc& d, uint32_t subresource) {
    if (d.kind == ResourceKind::Buffer) return {0, d.width, d.width, 1, d.width, 1, 1, d.width};
    const FormatInfo f = format_info(d.format);
    const uint32_t mips = mip_count(d), mip = subresource % mips, layer = subresource / mips;
    const auto level = [&](uint32_t m) {
        SubresourceLayout s;
        s.width = std::max(1u, d.width >> m); s.height = std::max(1u, d.height >> m); s.depth = std::max(1u, d.depth >> m);
        s.rows = (s.height + f.block - 1) / f.block;
        s.row_pitch = (s.width + f.block - 1) / f.block * f.bytes * std::max(1u, d.samples);
        s.slice_pitch = s.row_pitch * s.rows;
        s.size = size_t(s.slice_pitch) * s.depth;
        return s;
    };
    size_t chain = 0, before = 0;
    for (uint32_t m = 0; m < mips; ++m) { const size_t n = level(m).size; if (m < mip) before += n; chain += n; }
    SubresourceLayout l = level(mip);
    l.offset = chain * layer + before;
    return l;
}

}  // namespace nue::d3d11x
