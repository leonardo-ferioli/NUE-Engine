// From the console's memory to the renderer's: what a texture becomes there, and one level of one face of it at a time.
#pragma once
#include "texture/convert.hpp"
#include "texture/layout.hpp"

#include <cstddef>
#include <vector>

namespace nue::legacy::xbox::gfx::tex {

struct Recipe {
    RenderFormat to = kRender8888;
    bool decode = false;                                            // a compressed texture that the renderer gets as colours
    RowOptions row;
};
// `blocks`: the renderer has the compressed formats. Without them, and for what they cannot hold, a compressed texture is decoded: a picture of fewer than four texels
// either way, and one with a border whose levels have to be moved.
Recipe recipe_of(const TextureLayout& layout, uint32_t inverted_channels, bool blocks);

nue::d3d11x::ResourceDesc resource_of(const TextureLayout& layout, const Recipe& recipe);
nue::d3d11x::ViewDesc view_of(const TextureLayout& layout, const Recipe& recipe);

struct Pixels {
    std::vector<std::byte> bytes;
    uint32_t row_pitch = 0, slice_pitch = 0;                        // no gaps: what the renderer's level has, row after row
    nue::d3d11x::SubresourceData data() const { return {bytes, row_pitch, slice_pitch}; }
};
// Makes levels. It keeps its scratch memory, so one of them serves for all textures.
class Painter {
public:
    // `memory` is where the level begins: layout.level[level].bytes bytes.
    void paint(const TextureLayout& layout, const Recipe& recipe, uint32_t level, const uint8_t* memory, Pixels& out);

private:
    std::vector<uint8_t> rows_;
};

}  // namespace nue::legacy::xbox::gfx::tex
