// The registers of NV4097 that say what a shader has to do besides its program, by method.
#pragma once
#include <cstdint>

namespace nue::legacy::ps3::rsx::shaders {

enum ShaderMethod : uint32_t {
    kSurfaceFormat = 0x208, kColorTarget = 0x220, kAlphaTest = 0x304, kAlphaFunction = 0x308, kAlphaReference = 0x30C, kShadeModel = 0x368, kFogMode = 0x8CC, kFogParameters = 0x8D0,
    kViewportOffset = 0xA20, kViewportScale = 0xA30, kCoordinateControl = 0xB40, kTwoSidedColor = 0x142C, kClipControl = 0x1478, kVertexArrayFormat = 0x1740, kShaderControl = 0x1D60,
    kProgramStart = 0x1EA0, kPointSize = 0x1EE0, kPointSprites = 0x1EE8, kShaderPacker = 0x1FEC, kOutputMask = 0x1FF4, kBranchBits = 0x1FF8,
};

// Colour formats 11 to 13 (four halves, four floats, one float) keep what the program gives; the others round it to a few bits.
inline bool holds_floats(uint32_t surface_format) { const uint32_t color = surface_format & 31; return color >= 11 && color <= 13; }

}  // namespace nue::legacy::ps3::rsx::shaders
