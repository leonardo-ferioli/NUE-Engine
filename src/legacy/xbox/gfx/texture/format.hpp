// The colour formats of the texture stages by number (kTextureFormat, bits 8 to 15): how their texels lie in memory, how many bytes they take, and what the renderer
// gets instead. README.md has the table in words. Names give the channels from the highest bit of the little-endian word down, as Direct3D's do.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"

namespace nue::legacy::xbox::gfx::tex {

using RenderFormat = nue::d3d11x::Format;

enum class Layout : uint8_t {
    Unknown,                                                        // no texture: a number that nobody has found a meaning for
    Swizzled,                                                       // texture/swizzle.hpp; the sizes are powers of two, in the format word
    Linear,                                                         // rows, kTextureControl1 bits 16 to 31 apart; the size is in kTextureImageRect; one level, two dimensions
    Compressed,                                                     // blocks of 4 x 4 texels in rows; the sizes are powers of two
};

// What the bits of a texel mean: which conversion of convert.hpp, or which block of blocks.hpp.
enum class Bits : uint8_t {
    None,
    Y8, AY8, A8, A8Y8, G8B8, R8B8,
    A1R5G5B5, X1R5G5B5, A4R4G4B4, R5G6B5, R6G5B5, R5G5B5A1, R4G4B4A4,
    A8R8G8B8, X8R8G8B8, A8B8G8R8, B8G8R8A8, R8G8B8A8,
    Index8,
    YUY2, UYVY, A4V6YB6A4U6YA6,
    Y16, YB16YA16,
    Depth24, DepthFloat24, Depth16, DepthFloat16,
    Bc1, Bc2, Bc3,
};

struct ColorFormat {
    const char* name;
    Layout layout;
    uint8_t bytes;                                                  // of a texel; of a block when compressed
    Bits bits;
    RenderFormat becomes;
};
constexpr uint32_t kColorFormats = 0x42;                            // 00 to 41
const ColorFormat& color_format(uint32_t number);                   // of any number: from 42 on they are unknown

// What the renderer's formats are called here. Everything that is colours becomes the first one: its bytes are those of a little-endian A8R8G8B8.
constexpr RenderFormat kRender8888 = RenderFormat::B8G8R8A8_UNORM, kRender16 = RenderFormat::R16_UNORM, kRender1616 = RenderFormat(35), kRenderFloat = RenderFormat::R32_FLOAT;
constexpr RenderFormat kRenderBc1 = RenderFormat::BC1_UNORM, kRenderBc2 = RenderFormat(74), kRenderBc3 = RenderFormat(77);

constexpr bool is_depth(Bits b) { return b == Bits::Depth24 || b == Bits::DepthFloat24 || b == Bits::Depth16 || b == Bits::DepthFloat16; }
constexpr bool in_pairs(Bits b) { return b == Bits::YUY2 || b == Bits::UYVY || b == Bits::A4V6YB6A4U6YA6; }       // two texels share a word of 32 bits

}  // namespace nue::legacy::xbox::gfx::tex
