// The pixel shader of one key, while it is written. pixel.cpp has what comes in and goes out, pixel_indirect.cpp the coordinates of the stages, pixel_tev.cpp the stages,
// pixel_end.cpp what follows them: alpha test, depth, fog, the colour as the frame buffer takes it.
#pragma once
#include "nue_legacy/dol/gfx/shader.hpp"
#include "shaders/code.hpp"
#include "shaders/fields.hpp"

#include <array>

namespace nue::legacy::dol::gx::shaders {

class PixelShader {
public:
    explicit PixelShader(const PixelKey& key);
    d3d11x::TranslatedShader make();

private:
    enum Member : uint32_t {
        kRegisters, kConstants, kTextureSize, kCoordinateScale, kIndirectMatrix, kFogColor, kFog, kAlphaReference, kZBias, kFogRange, kTarget,
    };
    using Color = std::array<Id, 4>;                                // r, g, b, a: whole numbers
    using Pair = std::array<Id, 2>;

    // ---- pixel.cpp
    Color raster(uint32_t channel);                                 // a lit colour between the vertices, 0 to 255
    Id place(uint32_t axis);                                        // of the pixel on the target: x and y with the half, z the depth
    Id console_place(uint32_t axis);                                // x or y in pixels of the console's frame buffer
    Pair texels(uint32_t coordinate);                               // a texture coordinate in texels, real
    Pair fixed(uint32_t coordinate);                                // the same with 7 bits after the point: what the console works with from there on
    Color sample(uint32_t map, const Pair& at, const Pair* lod_from = nullptr);                      // `at` fixed. lod_from: texels whose change gives the level of detail

    // ---- pixel_indirect.cpp
    void coordinates();                                             // of every stage that has a use for one
    Pair moved(const Indirect& i, uint32_t coordinate);             // what an indirect texel adds to the coordinate
    Color lookup(uint32_t n);                                       // the texel of an indirect stage
    Id wrapped(Id v, uint32_t mode);
    Id bump(const Indirect& i);                                     // the raster channel that an indirect texel makes

    // ---- pixel_tev.cpp
    void stage(uint32_t n);
    Color stage_raster(uint32_t n);
    Color stage_texel(uint32_t n);
    Id konst(uint32_t selection, uint32_t component);
    Id mixed(const Combiner& k, Id a, Id b, Id c, Id d);
    Id compared(const Combiner& k, Id condition, Id c, Id d);
    Id limited(const Combiner& k, Id v);

    // ---- pixel_end.cpp
    bool alpha_test(Id alpha);                                      // false: nothing passes, and the shader has ended
    Id depth();                                                     // 24 bits, of the triangle or of the texture
    Id fog(Id depth);                                               // 0 to 256
    Id range_adjusted(Id distance);
    void end();

    const PixelKey& key_;
    Code c_;
    d3d11x::TranslatedShader out_;
    uint32_t next_binding_ = 1;                                     // 0: the uniforms
    std::array<Id, 8> images_{}, samplers_{};
    std::array<Pair, 16> at_{};                                     // the coordinate of each stage
    std::array<Color, 4> registers_{};
    Color last_texel_{};                                            // of the last stage that has a texture, before its swap table: the Z texture reads it
};

}  // namespace nue::legacy::dol::gx::shaders
