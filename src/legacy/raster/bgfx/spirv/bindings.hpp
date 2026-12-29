// Where the two stages find their data. bgfx's Vulkan renderer fixes these numbers (descriptor set 0: the uniforms of the vertex stage, those of the pixel stage, then sixteen textures and sixteen samplers); the
// other renderers count each kind from 0, which shader/cross.cpp and shader/container.cpp take care of.
#pragma once

#include "nue_legacy/raster/program.hpp"

#include <cstdint>

namespace nue::legacy::raster::spirv {

inline constexpr uint32_t kVertexBlock = 0, kPixelBlock = 1, kFirstTexture = 2, kFirstSampler = 18;
inline constexpr uint32_t kTargetStage = PixelProgram::kMaxSamplers;       // the texture after the program's own: a copy of the target, for Source::target
inline constexpr uint32_t kStages = kTargetStage + 1;

// The vec4s of the vertex stage. [0]: x and y are multiplied by .xy, and .zw times w is added. [1]: z becomes (z + bias * w) * .x + w * .y, with the bias in .z.
inline constexpr uint32_t kVertexVectors = 2;

// The varyings, by location. The vertex inputs have their place in the vertex: position, color0, color1, texcoord, extra.
inline constexpr uint32_t kColor0 = 0, kColor1 = 1, kTexcoord = 2, kExtra = 3, kVaryings = 4;

// Uniforms are found by these names in bgfx. The textures are s_tex0 .. s_tex8.
inline constexpr char kVertexBlockName[] = "u_raster_vertex", kPixelBlockName[] = "u_raster_pixel";

}  // namespace nue::legacy::raster::spirv
