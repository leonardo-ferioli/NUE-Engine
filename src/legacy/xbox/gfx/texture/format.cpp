#include "texture/format.hpp"

#include <array>

namespace nue::legacy::xbox::gfx::tex {
namespace {

constexpr Layout Free = Layout::Unknown, Sw = Layout::Swizzled, Rows = Layout::Linear, Blocks = Layout::Compressed;

constexpr ColorFormat kNone{"unknown", Free, 0, Bits::None, kRender8888};

// 3D and 3E are Direct3D's numbers for the two layouts in rows; no test on a console has drawn them. 34 is read by its name.
constexpr std::array<ColorFormat, kColorFormats> kTable{{
    /* 00 */ {"Y8", Sw, 1, Bits::Y8, kRender8888},
    /* 01 */ {"AY8", Sw, 1, Bits::AY8, kRender8888},
    /* 02 */ {"A1R5G5B5", Sw, 2, Bits::A1R5G5B5, kRender8888},
    /* 03 */ {"X1R5G5B5", Sw, 2, Bits::X1R5G5B5, kRender8888},
    /* 04 */ {"A4R4G4B4", Sw, 2, Bits::A4R4G4B4, kRender8888},
    /* 05 */ {"R5G6B5", Sw, 2, Bits::R5G6B5, kRender8888},
    /* 06 */ {"A8R8G8B8", Sw, 4, Bits::A8R8G8B8, kRender8888},
    /* 07 */ {"X8R8G8B8", Sw, 4, Bits::X8R8G8B8, kRender8888},
    /* 08 */ kNone,
    /* 09 */ kNone,
    /* 0A */ kNone,
    /* 0B */ {"I8 A8R8G8B8", Sw, 1, Bits::Index8, kRender8888},
    /* 0C */ {"DXT1", Blocks, 8, Bits::Bc1, kRenderBc1},
    /* 0D */ kNone,
    /* 0E */ {"DXT2 DXT3", Blocks, 16, Bits::Bc2, kRenderBc2},
    /* 0F */ {"DXT4 DXT5", Blocks, 16, Bits::Bc3, kRenderBc3},
    /* 10 */ {"A1R5G5B5 in rows", Rows, 2, Bits::A1R5G5B5, kRender8888},
    /* 11 */ {"R5G6B5 in rows", Rows, 2, Bits::R5G6B5, kRender8888},
    /* 12 */ {"A8R8G8B8 in rows", Rows, 4, Bits::A8R8G8B8, kRender8888},
    /* 13 */ {"Y8 in rows", Rows, 1, Bits::Y8, kRender8888},
    /* 14 */ kNone,
    /* 15 */ kNone,
    /* 16 */ {"R8B8 in rows", Rows, 2, Bits::R8B8, kRender8888},
    /* 17 */ {"G8B8 in rows", Rows, 2, Bits::G8B8, kRender8888},
    /* 18 */ kNone,
    /* 19 */ {"A8", Sw, 1, Bits::A8, kRender8888},
    /* 1A */ {"A8Y8", Sw, 2, Bits::A8Y8, kRender8888},
    /* 1B */ {"AY8 in rows", Rows, 1, Bits::AY8, kRender8888},
    /* 1C */ {"X1R5G5B5 in rows", Rows, 2, Bits::X1R5G5B5, kRender8888},
    /* 1D */ {"A4R4G4B4 in rows", Rows, 2, Bits::A4R4G4B4, kRender8888},
    /* 1E */ {"X8R8G8B8 in rows", Rows, 4, Bits::X8R8G8B8, kRender8888},
    /* 1F */ {"A8 in rows", Rows, 1, Bits::A8, kRender8888},
    /* 20 */ {"A8Y8 in rows", Rows, 2, Bits::A8Y8, kRender8888},
    /* 21 */ kNone,
    /* 22 */ kNone,
    /* 23 */ kNone,
    /* 24 */ {"CR8YB8CB8YA8 (YUY2) in rows", Rows, 2, Bits::YUY2, kRender8888},
    /* 25 */ {"YB8CR8YA8CB8 (UYVY) in rows", Rows, 2, Bits::UYVY, kRender8888},
    /* 26 */ kNone,
    /* 27 */ {"R6G5B5", Sw, 2, Bits::R6G5B5, kRender8888},
    /* 28 */ {"G8B8", Sw, 2, Bits::G8B8, kRender8888},
    /* 29 */ {"R8B8", Sw, 2, Bits::R8B8, kRender8888},
    /* 2A */ {"depth X8Y24", Sw, 4, Bits::Depth24, kRenderFloat},
    /* 2B */ {"depth X8Y24 float", Sw, 4, Bits::DepthFloat24, kRenderFloat},
    /* 2C */ {"depth Y16", Sw, 2, Bits::Depth16, kRender16},
    /* 2D */ {"depth Y16 float", Sw, 2, Bits::DepthFloat16, kRenderFloat},
    /* 2E */ {"depth X8Y24 in rows", Rows, 4, Bits::Depth24, kRenderFloat},
    /* 2F */ {"depth X8Y24 float in rows", Rows, 4, Bits::DepthFloat24, kRenderFloat},
    /* 30 */ {"depth Y16 in rows", Rows, 2, Bits::Depth16, kRender16},
    /* 31 */ {"depth Y16 float in rows", Rows, 2, Bits::DepthFloat16, kRenderFloat},
    /* 32 */ {"Y16", Sw, 2, Bits::Y16, kRender16},
    /* 33 */ {"YB16YA16", Sw, 4, Bits::YB16YA16, kRender1616},
    /* 34 */ {"A4V6YB6A4U6YA6 in rows", Rows, 2, Bits::A4V6YB6A4U6YA6, kRender8888},
    /* 35 */ {"Y16 in rows", Rows, 2, Bits::Y16, kRender16},
    /* 36 */ {"YB16YA16 in rows", Rows, 4, Bits::YB16YA16, kRender1616},
    /* 37 */ {"R6G5B5 in rows", Rows, 2, Bits::R6G5B5, kRender8888},
    /* 38 */ {"R5G5B5A1", Sw, 2, Bits::R5G5B5A1, kRender8888},
    /* 39 */ {"R4G4B4A4", Sw, 2, Bits::R4G4B4A4, kRender8888},
    /* 3A */ {"A8B8G8R8", Sw, 4, Bits::A8B8G8R8, kRender8888},
    /* 3B */ {"B8G8R8A8", Sw, 4, Bits::B8G8R8A8, kRender8888},
    /* 3C */ {"R8G8B8A8", Sw, 4, Bits::R8G8B8A8, kRender8888},
    /* 3D */ {"R5G5B5A1 in rows", Rows, 2, Bits::R5G5B5A1, kRender8888},
    /* 3E */ {"R4G4B4A4 in rows", Rows, 2, Bits::R4G4B4A4, kRender8888},
    /* 3F */ {"A8B8G8R8 in rows", Rows, 4, Bits::A8B8G8R8, kRender8888},
    /* 40 */ {"B8G8R8A8 in rows", Rows, 4, Bits::B8G8R8A8, kRender8888},
    /* 41 */ {"R8G8B8A8 in rows", Rows, 4, Bits::R8G8B8A8, kRender8888},
}};

}  // namespace

const ColorFormat& color_format(uint32_t number) { return number < kColorFormats ? kTable[number] : kNone; }

}  // namespace nue::legacy::xbox::gfx::tex
