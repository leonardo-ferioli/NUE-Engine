// Sizes and offsets. Checked against the size of 6,012 texture files of a game: 1D and 2D modes, 1 to 16 bytes, mip chains, volumes.
#include "tiling/address.hpp"
#include <algorithm>
#include <bit>

namespace nue::d3d11x::tiling {

static uint32_t up(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }
static uint64_t up64(uint64_t v, uint64_t a) { return (v + a - 1) / a * a; }

bool valid(uint32_t m) { return is_linear(m) || is_1d(m) || is_2d(m); }

uint32_t best_mode(const ResourceDesc& d) {
    const FormatInfo f = format_info(d.format);
    if (d.kind == ResourceKind::Texture1D) return LinearAligned;
    if (d.kind == ResourceKind::Texture3D) return Thin1D;
    const Macro m = macro(std::max(1u, f.bytes));
    return d.samples > 1 || (d.width >= m.width && d.height >= m.height) ? Thin2D : Thin1D;   // in pixels, also for compressed formats
}
uint32_t best_depth_mode(const ResourceDesc& d) { return best_mode(d) == Thin2D ? Depth2D0 : Depth1D; }

// One plane; `at`: where it starts. Returns its alignment.
static uint32_t plane(const ResourceDesc& d, uint32_t mode, uint32_t block, uint32_t pitch, Plane& p) {
    const uint32_t e = p.element_bytes, samples = std::max(1u, d.samples);
    const Macro m = macro(e);
    const bool chain = d.mips > 1, volume = d.kind == ResourceKind::Texture3D;
    const uint32_t alignment = is_2d(mode) ? m.width * m.height * e * samples : 256;
    uint64_t at = 0;
    uint32_t base = 0;
    for (uint32_t i = 0; i < std::min(d.mips, kMaxLevels); ++i) {
        const auto size = [&](uint32_t v) { return (std::max(1u, (chain ? std::bit_ceil(v) : v) >> i) + block - 1) / block; };
        Level& l = p.levels[i];
        uint32_t w = size(d.width), h = size(d.height);
        l.width = (std::max(1u, d.width >> i) + block - 1) / block;
        l.height = (std::max(1u, d.height >> i) + block - 1) / block;
        l.slices = volume ? std::max(1u, d.depth >> i) : std::max(1u, d.layers);
        if (i) w = std::max(1u, base >> i); else if (pitch) w = pitch;
        if (i && is_2d(mode) && (w < m.width || h < m.height)) mode = to_1d(mode);
        l.mode = mode;
        if (is_2d(mode)) { l.pitch = up(w, m.width); l.rows = up(h, m.height); }
        else if (is_1d(mode)) { l.pitch = up(w, 8); l.rows = up(h, 8); }
        else { l.pitch = mode == LinearGeneral ? w : up(w, std::max(64u, 256 / e)); l.rows = h; }
        if (!i) base = l.pitch;
        l.slice_bytes = up64(uint64_t(l.pitch) * l.rows * e * samples, 256);
        at = up64(at, is_2d(mode) ? alignment : 256);
        l.offset = at;
        at += l.slice_bytes * l.slices;
    }
    p.size = at;
    return alignment;
}

bool compute(const ResourceDesc& desc, uint32_t mode, Layout& out, uint32_t pitch, bool htile) {
    out = {};
    ResourceDesc d = desc;
    d.mips = std::max(1u, d.mips);
    const FormatInfo f = format_info(d.format);
    if (!valid(mode) || !f.bytes || !std::has_single_bit(f.bytes) || d.kind == ResourceKind::Buffer || !d.width) return false;
    out.levels = std::min(d.mips, kMaxLevels);
    out.samples = std::max(1u, d.samples);
    const auto add = [&](PlaneKind kind, uint32_t bytes, uint32_t block) {
        Plane& p = out.planes[out.plane_count++];
        p.kind = kind; p.element_bytes = bytes;
        const uint32_t a = plane(d, mode, block, pitch, p);
        out.alignment = std::max(out.alignment, a);
        p.offset = up64(out.size, a);
        out.size = p.offset + p.size;
    };
    if (!(d.bind & BindDepthStencil)) { add(PlaneKind::Color, f.bytes, f.block); return true; }
    const bool stencil = d.format == Format::R32G8X24_TYPELESS || d.format == Format::D32_FLOAT_S8X24_UINT || d.format == Format::R24G8_TYPELESS || d.format == Format::D24_UNORM_S8_UINT;
    add(PlaneKind::Depth, std::min(4u, f.bytes), 1);
    if (stencil) add(PlaneKind::Stencil, 1, 1);
    if (htile && is_2d(mode)) {   // 4 bytes for 8 x 8 pixels
        Plane& p = out.planes[out.plane_count++];
        const Level& l = out.planes[0].levels[0];
        p.kind = PlaneKind::HTile; p.element_bytes = 4;
        p.levels[0] = {0, up64(uint64_t(up(l.pitch, 512) / 8) * (up(l.rows, 512) / 8) * 4, 2048), up(l.pitch, 512) / 8, up(l.rows, 512) / 8, (l.width + 7) / 8, (l.height + 7) / 8, l.slices, LinearAligned};
        p.size = p.levels[0].slice_bytes * l.slices;
        p.offset = up64(out.size, out.alignment);
        out.size = p.offset + p.size;
    }
    return true;
}

}  // namespace nue::d3d11x::tiling
