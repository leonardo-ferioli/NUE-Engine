// The bits of the registers that the shaders are made from, with names. The keys keep registers as they are, so that the same functions read both.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::dol::gx::shaders {

constexpr uint32_t bits(uint32_t value, uint32_t at, uint32_t count) { return value >> at & ((1u << count) - 1); }
constexpr int32_t signed_bits(uint32_t value, uint32_t at, uint32_t count) { return int32_t(value << (32 - at - count)) >> (32 - count); }

// ---- BP 0x00, 0x40, 0x41, 0x43
constexpr uint32_t coordinate_count(uint32_t general) { return bits(general, 0, 4) < 8 ? bits(general, 0, 4) : 8; }
constexpr uint32_t stage_count(uint32_t general) { return bits(general, 10, 4) + 1; }
constexpr uint32_t indirect_count(uint32_t general) { return bits(general, 16, 3) < 4 ? bits(general, 16, 3) : 4; }

// ---- 0xC0 + 2n and 0xC1 + 2n: one half of a TEV stage, target = d (+ or -) mix(a, b, c)
struct Combiner {
    uint32_t a, b, c, d;
    uint32_t bias;                              // 0 none, 1 +128, 2 -128, 3: a comparison instead of a mix
    uint32_t op;                                // 1: subtract; of a comparison: equal instead of greater
    uint32_t clamp;                             // 1: to 0..255, 0: to 11 bits with sign
    uint32_t scale;                             // 1, 2, 4, 1/2; of a comparison: what is compared (red, 16 bits, 24 bits, each channel)
    uint32_t target;
    constexpr bool compares() const { return bias == 3; }
    constexpr bool reads(uint32_t first, uint32_t last) const { return in(a, first, last) || in(b, first, last) || in(c, first, last) || in(d, first, last); }
private:
    static constexpr bool in(uint32_t v, uint32_t first, uint32_t last) { return v >= first && v <= last; }
};
constexpr Combiner color_combiner(uint32_t r) {
    return {bits(r, 12, 4), bits(r, 8, 4), bits(r, 4, 4), bits(r, 0, 4), bits(r, 16, 2), bits(r, 18, 1), bits(r, 19, 1), bits(r, 20, 2), bits(r, 22, 2)};
}
constexpr Combiner alpha_combiner(uint32_t r) {
    return {bits(r, 13, 3), bits(r, 10, 3), bits(r, 7, 3), bits(r, 4, 3), bits(r, 16, 2), bits(r, 18, 1), bits(r, 19, 1), bits(r, 20, 2), bits(r, 22, 2)};
}
enum ColorArgument : uint32_t { kTexelColor = 8, kTexelAlpha = 9, kRasterColor = 10, kRasterAlpha = 11, kOne = 12, kHalf = 13, kKonst = 14, kZero = 15 };
enum AlphaArgument : uint32_t { kAlphaTexel = 4, kAlphaRaster = 5, kAlphaKonst = 6, kAlphaZero = 7 };
constexpr uint32_t kSwapBits = 15;                                              // of an alpha register: the tables for the raster colour (0-1) and the texel (2-3)

struct StageReads { bool texel, raster, color_konst, alpha_konst; };
constexpr StageReads stage_reads(uint32_t color, uint32_t alpha) {
    const Combiner c = color_combiner(color), a = alpha_combiner(alpha);
    return {c.reads(kTexelColor, kTexelAlpha) || a.reads(kAlphaTexel, kAlphaTexel), c.reads(kRasterColor, kRasterAlpha) || a.reads(kAlphaRaster, kAlphaRaster),
            c.reads(kKonst, kKonst), a.reads(kAlphaKonst, kAlphaKonst)};
}

// ---- 0x28 + n/2: where a stage has its texel and its raster colour from
struct Order { uint32_t map, coordinate, enable, channel; };
enum RasterChannel : uint32_t { kBump = 5, kBumpWide = 6, kNothing = 7 };       // 0 and 1 are the colours; 2, 3 and 4 are as good as 7
constexpr uint32_t order_shift(uint32_t stage) { return stage & 1 ? 12 : 0; }
constexpr Order stage_order(const std::array<uint32_t, 8>& orders, uint32_t stage) {
    const uint32_t r = orders[stage / 2] >> order_shift(stage);
    return {bits(r, 0, 3), bits(r, 3, 3), bits(r, 6, 1), bits(r, 7, 3)};
}
constexpr uint32_t packed(const Order& o, uint32_t stage) { return (o.map | o.coordinate << 3 | o.enable << 6 | o.channel << 7) << order_shift(stage); }

// ---- 0xF6 + n: the constant that a stage takes, two stages in a register; and half a swap table in each
constexpr uint32_t konst_shift(uint32_t stage) { return stage & 1 ? 14 : 4; }
constexpr uint32_t color_konst(const std::array<uint32_t, 8>& konst, uint32_t stage) { return bits(konst[stage / 2], konst_shift(stage), 5); }
constexpr uint32_t alpha_konst(const std::array<uint32_t, 8>& konst, uint32_t stage) { return bits(konst[stage / 2], konst_shift(stage) + 5, 5); }
constexpr std::array<uint32_t, 4> swap_table(const std::array<uint32_t, 8>& konst, uint32_t table) {
    return {bits(konst[2 * table], 0, 2), bits(konst[2 * table], 2, 2), bits(konst[2 * table + 1], 0, 2), bits(konst[2 * table + 1], 2, 2)};
}

// ---- 0x10 + n: what a stage does to its coordinate
struct Indirect {
    uint32_t lookup;                            // the indirect stage whose texel moves the coordinate
    uint32_t format;                            // how many of its bits do: 8, 5, 4, 3
    uint32_t bias;                              // a bit for each of s, t, u
    uint32_t bump;                              // the component whose other bits are the bump alpha: 0 none, 1 s, 2 t, 3 u
    uint32_t matrix;                            // 0 none, 1-3
    uint32_t kind;                              // 0 the matrix; 1 and 2: the coordinate times s or t, with only the scale of the matrix
    uint32_t wrap_s, wrap_t;                    // 0 off; 1-5: 256, 128, 64, 32, 16 texels; 6 and 7: 0
    uint32_t plain_lod;                         // 1: the level of detail is the one of the coordinate before all this
    uint32_t add_previous;
    constexpr bool moves() const { return matrix != 0; }
};
constexpr Indirect stage_indirect(uint32_t r) {
    return {bits(r, 0, 2), bits(r, 2, 2), bits(r, 4, 3), bits(r, 7, 2), bits(r, 9, 2), bits(r, 11, 2), bits(r, 13, 3), bits(r, 16, 3), bits(r, 19, 1), bits(r, 20, 1)};
}
constexpr uint32_t packed(const Indirect& i) {
    return i.lookup | i.format << 2 | i.bias << 4 | i.bump << 7 | i.matrix << 9 | i.kind << 11 | i.wrap_s << 13 | i.wrap_t << 16 | i.plain_lod << 19 | i.add_previous << 20;
}
constexpr uint32_t lookup_map(uint32_t orders, uint32_t lookup) { return bits(orders, 6 * lookup, 3); }                 // 0x27
constexpr uint32_t lookup_coordinate(uint32_t orders, uint32_t lookup) { return bits(orders, 6 * lookup + 3, 3); }

// ---- 0xF3: does a pixel with this alpha stay?
struct AlphaTest { uint32_t first, second, logic; };                            // 0 never, 1 <, 2 ==, 3 <=, 4 >, 5 !=, 6 >=, 7 always; 0 and, 1 or, 2 xor, 3 xnor
constexpr AlphaTest alpha_test(uint32_t r) { return {bits(r, 16, 3), bits(r, 19, 3), bits(r, 22, 2)}; }
constexpr uint32_t packed(const AlphaTest& t) { return t.first << 16 | t.second << 19 | t.logic << 22; }
constexpr uint32_t kNever = 0, kAlways = 7;
constexpr uint32_t kPasses = kAlways << 16 | kAlways << 19, kFails = 0;         // the registers that stand for all with the same outcome

// ---- PixelKey::fog, as in 0xF1, and PixelKey::z_texture, as in 0xF5
constexpr uint32_t fog_type(uint32_t fog) { return bits(fog, 21, 3); }          // 0 off, 2 linear, 4 1-2^(-8x), 5 1-2^(-8x^2), 6 and 7 the same from the other end
constexpr bool fog_orthographic(uint32_t fog) { return bits(fog, 20, 1) != 0; }
constexpr uint32_t kFogAdjusted = 1u << 10, kZWritten = 1u << 4;
enum PixelFormatBits : uint32_t { kSixBits = 1, kDithered = 2 };

// ---- XF 0x100E-0x1011: one channel of light
struct Channel {
    bool vertex_material, lit, vertex_ambient;
    uint32_t lights;                            // a bit for each
    uint32_t diffuse;                           // 0 none, 1 with sign, 2 not below 0
    uint32_t attenuation;                       // 0 and 2 none, 1 specular, 3 spot
};
constexpr Channel channel(uint32_t r) {
    return {bits(r, 0, 1) != 0, bits(r, 1, 1) != 0, bits(r, 6, 1) != 0, bits(r, 2, 4) | bits(r, 11, 4) << 4, bits(r, 7, 2), bits(r, 9, 2)};
}
constexpr uint32_t packed(const Channel& c) {
    return uint32_t(c.vertex_material) | uint32_t(c.lit) << 1 | (c.lights & 15) << 2 | uint32_t(c.vertex_ambient) << 6 | c.diffuse << 7 | c.attenuation << 9 | c.lights >> 4 << 11;
}

// ---- XF 0x1040 + n: one generated coordinate
struct Texgen {
    uint32_t projected;                         // 1: 3x4, with a q
    uint32_t three;                             // 1: the source is (a, b, c, 1), 0: (a, b, 1, 1)
    uint32_t type;                              // 0 matrix, 1 emboss, 2 and 3 the lit colours
    uint32_t source;                            // 0 position, 1 normal, 2 colours, 3 binormal, 4 tangent, 5-12 coordinates
    uint32_t emboss_source, emboss_light;
};
constexpr Texgen texgen(uint32_t r) { return {bits(r, 1, 1), bits(r, 2, 1), bits(r, 4, 3), bits(r, 7, 5), bits(r, 12, 3), bits(r, 15, 3)}; }
constexpr uint32_t packed(const Texgen& t) { return t.projected << 1 | t.three << 2 | t.type << 4 | t.source << 7 | t.emboss_source << 12 | t.emboss_light << 15; }
constexpr uint32_t post_row(uint32_t r) { return bits(r, 0, 6); }               // 0x1050 + n
constexpr bool post_normalizes(uint32_t r) { return bits(r, 8, 1) != 0; }

}  // namespace nue::legacy::dol::gx::shaders
