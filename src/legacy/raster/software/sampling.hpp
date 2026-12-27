// How a pixel program reads a texture.
#pragma once

#include "surface.hpp"

namespace nue::legacy::raster::software {

// Op::fetch: the texel at[0], at[1] of level at[2], each rounded to a whole number; zeros outside.
Four fetch(const Surface& surface, const float* at);

// Op::sample and Op::sample_level at (u, v), 0 to 1 across the picture. `lod` says how much smaller than the texture the picture is, as a power of two: above 0 the texture shrinks and Sampler::min says how
// to filter, else Sampler::mag. The nearest level is taken as Vulkan does: half goes to the larger picture.
Four sample(const Surface& surface, const Sampler& sampler, float u, float v, float lod);

// The `lod` of Op::sample, from the coordinates (two floats each) at the upper left pixel of a block of 2 x 2 and at its neighbours to the right and below: one for the four pixels, the length of the longer
// of the two steps in texels. Minus infinity when nothing changes.
float level_of_detail(const Surface& surface, const float* here, const float* right, const float* below);
// Whether `lod` makes a difference at all: only then is a program run for blocks of 2 x 2 pixels.
bool needs_level_of_detail(const Surface& surface, const Sampler& sampler);

}  // namespace nue::legacy::raster::software
