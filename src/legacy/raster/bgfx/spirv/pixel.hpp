// A pixel program (raster/program.hpp) as a SPIR-V module for the pixel stage. The meaning of every operation is the one that the CPU device gives it (src/legacy/raster/README.md, "What a device does").
#pragma once

#include "bindings.hpp"
#include "writer.hpp"

namespace nue::legacy::raster::spirv {

struct PixelModule {
    Words words;
    // The vec4s of the uniform block, one after the other: the program's constants; width, height and levels of each texture that `fetch` reads (bit n of `sized`: texture n), because it has to know what lies
    // outside; and the bias of the depth in .x, when the module adds it itself.
    uint32_t constants = 0;
    uint8_t sized = 0;
    bool bias = false;
    uint16_t sampled = 0, fetched = 0;                         // the stages it reads with their sampler, and without one. The stage kTargetStage is the copy of the target

    uint32_t bias_at() const;                                  // the place of that vec4
    uint32_t vectors() const { return bias_at() + (bias ? 1 : 0); }
    uint16_t stages() const { return uint16_t(sampled | fetched); }
};

// `bias`: the module adds a bias to the depth of the triangle and writes the sum, cut to 0..1. The vertex stage can do that for less, but not when a corner leaves the range of depths that way.
// The program must have passed check().
PixelModule translate(const PixelProgram& program, bool bias = false);

}  // namespace nue::legacy::raster::spirv
