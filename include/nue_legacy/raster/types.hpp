// Words of the renderer that the command streams of older consoles draw through: PlayStation, PlayStation 2, PSP, Nintendo 64, and after them Dreamcast, Saturn and Game Boy. Those machines
// had no API and no shaders: a game sent commands or registers to a chip with fixed functions. The layer of each console interprets its stream, keeps the chip's memory and state, and says here
// what to draw, with one small pixel program for each combination of the chip's functions (program.hpp).
//
//   device.hpp    the renderer as an interface (Level B of docs/LEGACY_LAYERS.md)
//   null.hpp      hashes every call: tests without a graphics card compare the hash
//   software.hpp  draws on the CPU, slowly and exactly the same everywhere: tests look at pixels, and it says what a program means
//   bgfx/         NUE's renderer: the module nue_legacy_raster_bgfx
#pragma once

#include <cstdint>

namespace nue::legacy::raster {

// Handles. 0 is none. A handle is not used again after destroy().
struct Texture { uint32_t id = 0; explicit operator bool() const { return id != 0; } friend bool operator==(Texture, Texture) = default; };
struct Program { uint32_t id = 0; explicit operator bool() const { return id != 0; } friend bool operator==(Program, Program) = default; };

struct Float4 { float x = 0, y = 0, z = 0, w = 0; friend bool operator==(const Float4&, const Float4&) = default; };
struct Rect { int32_t x = 0, y = 0, width = 0, height = 0; friend bool operator==(const Rect&, const Rect&) = default; };

// Every format reads as numbers from 0 to 1 in a program: an index or a bit pattern is value * 255 or value * 65535, rounded.
enum class Format : uint8_t {
    rgba8,          // bytes R, G, B, A
    rgb5a1,         // 16 bits, red in the low ones, the top bit is alpha: how PlayStation, PlayStation 2 and PSP keep it
    r8,             // indices, 8-bit memory
    r16,            // 16-bit memory as it is
    rgba16f,        // intermediate results above 1
    depth,          // a depth buffer (with 8 bits of stencil); only as the depth of a pass
    count
};
inline constexpr uint32_t bytes_per_pixel(Format f) {
    constexpr uint32_t size[] = {4, 2, 1, 2, 8, 4};
    return f < Format::count ? size[unsigned(f)] : 0;
}

enum class Filter : uint8_t { point, linear };
enum class Wrap : uint8_t { repeat, mirror, clamp };
enum class Topology : uint8_t { points, lines, triangles };       // strips, fans, quads and rectangles are made triangles by the console's layer
enum class Compare : uint8_t { never, less, equal, less_equal, greater, not_equal, greater_equal, always };
enum class Cull : uint8_t { none, clockwise, counter_clockwise };  // as seen on the screen
enum class BlendFactor : uint8_t { zero, one, src_color, inv_src_color, src_alpha, inv_src_alpha, dst_alpha, inv_dst_alpha, dst_color, inv_dst_color, constant, inv_constant };
enum class BlendOp : uint8_t { add, subtract, reverse_subtract, min, max };
enum class StencilOp : uint8_t { keep, zero, replace, increment, decrement, invert };

// The one vertex of every console, already transformed by the console's layer.
struct Vertex {
    float x = 0, y = 0, z = 0, w = 1;      // clip space: seen when -w <= x <= w, -w <= y <= w (y grows upwards) and 0 <= z <= w. A 2D chip passes w = 1, and then nothing below is corrected for perspective
    float s = 0, t = 0, q = 1, fog = 0;    // the program input `texcoord`
    float s1 = 0, t1 = 0, u = 0, v = 0;    // the program input `extra`: a second pair of coordinates, or whatever the layer needs
    uint8_t color0[4] = {255, 255, 255, 255}, color1[4] = {0, 0, 0, 0};   // R, G, B, A
};
static_assert(sizeof(Vertex) == 56);

}  // namespace nue::legacy::raster
