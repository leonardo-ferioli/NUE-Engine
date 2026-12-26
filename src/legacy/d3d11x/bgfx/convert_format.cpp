#include "bgfx/convert.hpp"

namespace nue::d3d11x {
using F = d3d::Format;
// Direct3D gives the stencil in green. Titles of the console read it in red, or both and take what is there; red has no meaning on the PC, so it gets the stencil too.
static constexpr std::array<uint8_t, 4> kStencil{0, 0, 4, 4};

NativeFormat native_format(Format f) {
    switch (uint32_t(f)) {   // DXGI_FORMAT
        case 2: return {F::RGBA32Float}; case 3: return {F::RGBA32Uint}; case 4: return {F::RGBA32Sint};
        case 6: return {F::RGB32Float}; case 7: return {F::RGB32Uint}; case 8: return {F::RGB32Sint};
        case 10: return {F::RGBA16Float}; case 11: return {F::RGBA16Unorm}; case 12: return {F::RGBA16Uint}; case 13: return {F::RGBA16Snorm}; case 14: return {F::RGBA16Sint};
        case 16: return {F::RG32Float}; case 17: return {F::RG32Uint}; case 18: return {F::RG32Sint};
        case 20: return {F::D32S8}; case 21: return {F::R32Float}; case 22: return {F::R8Uint, kStencil, true};
        case 24: return {F::RGB10A2Unorm}; case 25: return {F::RGB10A2Uint}; case 26: return {F::RG11B10Float};
        case 28: return {F::RGBA8Unorm}; case 29: return {F::RGBA8Srgb}; case 30: return {F::RGBA8Uint}; case 31: return {F::RGBA8Snorm}; case 32: return {F::RGBA8Sint};
        case 34: return {F::RG16Float}; case 35: return {F::RG16Unorm}; case 36: return {F::RG16Uint}; case 37: return {F::RG16Snorm}; case 38: return {F::RG16Sint};
        case 40: return {F::D32}; case 41: return {F::R32Float}; case 42: return {F::R32Uint}; case 43: return {F::R32Sint};
        case 45: return {F::D24S8}; case 46: return {F::R32Float}; case 47: return {F::R8Uint, kStencil, true};
        case 49: return {F::RG8Unorm}; case 50: return {F::RG8Uint}; case 51: return {F::RG8Snorm}; case 52: return {F::RG8Sint};
        case 54: return {F::R16Float}; case 55: return {F::D16}; case 56: return {F::R16Unorm}; case 57: return {F::R16Uint}; case 58: return {F::R16Snorm}; case 59: return {F::R16Sint};
        case 61: return {F::R8Unorm}; case 62: return {F::R8Uint}; case 63: return {F::R8Snorm}; case 64: return {F::R8Sint}; case 65: return {F::R8Unorm, {4, 4, 4, 0}};
        case 67: return {F::RGB9E5Float};
        case 71: return {F::BC1Unorm}; case 72: return {F::BC1Srgb}; case 74: return {F::BC2Unorm}; case 75: return {F::BC2Srgb}; case 77: return {F::BC3Unorm}; case 78: return {F::BC3Srgb};
        case 80: return {F::BC4Unorm}; case 81: return {F::BC4Snorm}; case 83: return {F::BC5Unorm}; case 84: return {F::BC5Snorm};
        case 85: return {F::B5G6R5Unorm}; case 86: return {F::B5G5R5A1Unorm}; case 87: return {F::BGRA8Unorm}; case 88: return {F::BGRA8Unorm, {0, 1, 2, 5}};
        case 91: return {F::BGRA8Srgb}; case 93: return {F::BGRA8Srgb, {0, 1, 2, 5}};
        case 95: return {F::BC6HUfloat}; case 96: return {F::BC6HSfloat}; case 98: return {F::BC7Unorm}; case 99: return {F::BC7Srgb}; case 115: return {F::B4G4R4A4Unorm};
        default: return {};
    }
}

F::Enum storage_format(Format f, bool depth) {
    if (depth) {
        switch (uint32_t(f)) { case 19: return F::D32S8; case 39: case 41: return F::D32; case 44: return F::D24S8; case 53: case 56: return F::D16; default: break; }
    }
    switch (uint32_t(f)) {
        case 1: return F::RGBA32Float; case 5: return F::RGB32Float; case 9: return F::RGBA16Float; case 15: return F::RG32Float; case 19: return F::D32S8; case 23: return F::RGB10A2Unorm;
        case 27: return F::RGBA8Unorm; case 33: return F::RG16Float; case 39: return F::R32Float; case 44: return F::D24S8; case 48: return F::RG8Unorm; case 53: return F::R16Float;
        case 60: return F::R8Unorm; case 70: return F::BC1Unorm; case 73: return F::BC2Unorm; case 76: return F::BC3Unorm; case 79: return F::BC4Unorm; case 82: return F::BC5Unorm;
        case 90: case 92: return F::BGRA8Unorm; case 94: return F::BC6HUfloat; case 97: return F::BC7Unorm;
        default: return native_format(f).format;
    }
}

}  // namespace nue::d3d11x
