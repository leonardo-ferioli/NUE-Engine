// The video of the Nintendo DS on the processor of the host: two 2D engines, the geometry engine, a rasterizer, capture. The pictures are plain arrays: nue_legacy_lcd
// shows them.
#pragma once
#include "nue_legacy/nds/parts.hpp"

#include <memory>
#include <vector>

namespace nue::legacy::nds {

// ---- between the geometry engine and whoever draws
struct Vertex3d {
    int32_t x = 0, y = 0;                       // pixels of the 3D picture, from the upper left
    int32_t z = 0, w = 0;                       // depth of 24 bits; the clip space w
    uint8_t color[3] = {};                      // 0 to 63
    int16_t s = 0, t = 0;                       // 4 bits of fraction
};
struct Polygon3d {
    uint32_t attributes = 0;                    // POLYGON_ATTR
    uint32_t texture = 0, palette = 0;          // TEXIMAGE_PARAM, PLTT_BASE
    uint8_t vertices = 0;                       // 3 to 10
    uint16_t first = 0;                         // in Frame3d::vertices
    bool front = true, translucent = false;
};
struct Frame3d {
    std::vector<Vertex3d> vertices;
    std::vector<Polygon3d> polygons;            // in the order in which they are drawn
    bool depth_by_w = false;
    uint32_t disp3dcnt = 0, clear_color = 0, clear_depth = 0, clear_image = 0, alpha_test = 0, fog_color = 0, fog_offset = 0;
    uint16_t edge_colors[8] = {}, toon_table[32] = {};
    uint8_t fog_table[32] = {};
};
// Texture memory and texture palettes as the banks give them: pages of 16 KiB, null where there is nothing. `generation` grows when any of it is written.
struct TextureMemory { std::array<const uint8_t*, 32> texels{}; std::array<const uint8_t*, 6> palettes{}; uint64_t generation = 0; };

class Rasterizer3d {
public:
    virtual ~Rasterizer3d() = default;
    // kWidth * kHeight pixels: bits 0 to 5 red, 8 to 13 green, 16 to 21 blue, 24 to 28 alpha.
    virtual void draw(const Frame3d& frame, const TextureMemory& textures, std::span<uint32_t> out) = 0;
};
std::unique_ptr<Rasterizer3d> create_software_rasterizer();

std::unique_ptr<VideoUnit> create_video_unit(std::unique_ptr<Rasterizer3d> rasterizer);

}  // namespace nue::legacy::nds
