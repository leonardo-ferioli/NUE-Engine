// The states of a draw in the words of bgfx. Nothing here needs a graphics card: test_state.cpp looks at the results.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <bgfx/bgfx.h>

namespace nue::legacy::raster::gpu {

struct State {
    uint64_t bits = 0;                                         // BGFX_STATE_*
    uint32_t constant = 0;                                     // of the blending: 0xRRGGBBAA. bgfx has it in 8 bits
    uint32_t stencil = BGFX_STENCIL_NONE, stencil_write = BGFX_STENCIL_NONE;
};

// `color`, `depth`: what the pass draws to. `mirrored`: the renderer sees the picture upside down, so that what turns to the right turns to the left there.
State state_of(const DrawDesc& draw, bool color, bool depth, bool mirrored);

// The flags of a texture and its sampler, for bgfx::setTexture.
uint32_t sampler_flags(const Sampler& sampler);

}  // namespace nue::legacy::raster::gpu
