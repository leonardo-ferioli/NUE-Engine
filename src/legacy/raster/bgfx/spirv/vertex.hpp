// The one vertex stage: takes the vertex of raster/types.hpp to the renderer's clip space and hands the colours and the coordinates on. Two vec4s (bindings.hpp) say how: the viewport is a scale and a shift here,
// so that a pass whose draws have different viewports stays one view of bgfx, and so are OpenGL's upside-down rows and its depth from -1 to 1.
#pragma once

#include "bindings.hpp"
#include "writer.hpp"

namespace nue::legacy::raster::spirv {

Words vertex_module();

}  // namespace nue::legacy::raster::spirv
