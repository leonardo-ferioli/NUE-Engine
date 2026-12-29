#include "texture/picture.hpp"

#include "texture/blocks.hpp"
#include "texture/swizzle.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

using namespace nue::d3d11x;

// Texels in rows, by where the first one is, how they are packed and how large the level is.
struct Texels { const uint8_t* first; uint32_t row_pitch, slice_pitch; Bits bits; uint32_t bytes; };

// Copies a level whose texels need no other change: `out` has rows without gaps.
void unswizzle_into(const Level& l, const Texels& t, const uint8_t* memory, uint8_t* out) { unswizzle({l.width, l.height, l.depth, t.bytes}, memory, out, t.row_pitch, t.slice_pitch); }

}  // namespace

Recipe recipe_of(const TextureLayout& t, uint32_t inverted, bool blocks) {
    Recipe r;
    r.to = t.format->becomes;
    r.row.flip = flip_of(inverted);
    if (t.format->layout != Layout::Compressed) return r;
    r.row.flip = 0;
    r.decode = !blocks || t.level[0].width < 4 || t.level[0].height < 4 || (t.border && t.levels > 1);
    if (r.decode) r.to = kRender8888;
    return r;
}

ResourceDesc resource_of(const TextureLayout& t, const Recipe& r) {
    ResourceDesc d;
    d.kind = t.shape == frag::Shape::Volume ? ResourceKind::Texture3D : ResourceKind::Texture2D;
    d.width = t.level[0].width;
    d.height = t.level[0].height;
    d.depth = t.level[0].depth;
    d.layers = t.faces;
    d.mips = t.levels;
    d.format = r.to;
    d.bind = BindShaderResource;
    d.misc = t.shape == frag::Shape::Cube ? uint32_t(MiscTextureCube) : 0;
    return d;
}

ViewDesc view_of(const TextureLayout& t, const Recipe& r) {
    ViewDesc d;
    d.dim = t.shape == frag::Shape::Cube ? ViewDim::Cube : t.shape == frag::Shape::Volume ? ViewDim::Texture3D : ViewDim::Texture2D;
    d.format = r.to;
    d.mips = t.levels;
    d.layers = t.faces;
    d.elements = 0;
    return d;
}

void Painter::paint(const TextureLayout& t, const Recipe& r, uint32_t n, const uint8_t* memory, Pixels& out) {
    const Level& l = t.level[n];
    const ColorFormat& f = *t.format;
    // The renderer's level halves that of level 0, which is what lies in memory unless there is a border.
    const uint32_t width = std::max(t.level[0].width >> n, 1u), height = std::max(t.level[0].height >> n, 1u), depth = std::max(t.level[0].depth >> n, 1u);
    if (f.layout == Layout::Compressed && !r.decode) {
        out.row_pitch = blocks_of(width) * f.bytes;
        out.slice_pitch = out.row_pitch * blocks_of(height);
        out.bytes.resize(size_t(out.slice_pitch) * depth);
        order_blocks({width, height, depth}, f.bytes, memory, reinterpret_cast<uint8_t*>(out.bytes.data()));
        return;
    }

    out.row_pitch = width * format_info(r.to).bytes;
    out.slice_pitch = out.row_pitch * height;
    out.bytes.resize(size_t(out.slice_pitch) * depth);
    uint8_t* const to = reinterpret_cast<uint8_t*>(out.bytes.data());
    Texels texels{memory, l.width * f.bytes, l.width * f.bytes * l.height, f.bits, f.bytes};
    const bool moved = t.border && n > 0;
    if (f.layout == Layout::Linear) {
        texels.row_pitch = t.pitch;
    } else if (f.layout == Layout::Compressed) {
        texels = {nullptr, l.width * 4, l.width * 4 * l.height, Bits::A8R8G8B8, 4};
        rows_.resize(size_t(texels.slice_pitch) * l.depth);
        decode_blocks({l.width, l.height, l.depth}, f.bits, memory, rows_.data());
        texels.first = rows_.data();
    } else if (!moved && same_bytes(f.bits, r.row)) {
        return unswizzle_into(l, texels, memory, to);
    } else {
        rows_.resize(size_t(texels.slice_pitch) * l.depth);
        unswizzle_into(l, texels, memory, rows_.data());
        texels.first = rows_.data();
    }

    // The shader knows one border for all levels, a part of the size, while in memory it has four texels at each of them. So the picture of a smaller level is moved to
    // where the shader looks for it, and of its border as much comes along as fits: two texels, one, none.
    const uint32_t skip = moved ? kBorderTexels - (kBorderTexels >> n) : 0;
    const uint32_t left = skip, top = t.axes > 1 ? skip : 0, front = t.axes > 2 ? skip : 0;
    const uint32_t there = std::min(width, l.width - left), pixel = format_info(r.to).bytes;
    for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) {
        const uint32_t slice = std::min(z + front, l.depth - 1), line = std::min(y + top, l.height - 1);
        uint8_t* const row = to + size_t(z) * out.slice_pitch + size_t(y) * out.row_pitch;
        convert_row(texels.bits, texels.first + size_t(slice) * texels.slice_pitch + size_t(line) * texels.row_pitch + size_t(left) * texels.bytes, there, r.row, row);
        for (uint32_t x = there; x < width; ++x) std::memcpy(row + size_t(x) * pixel, row + size_t(there - 1) * pixel, pixel);
    }
}

}  // namespace nue::legacy::xbox::gfx::tex
