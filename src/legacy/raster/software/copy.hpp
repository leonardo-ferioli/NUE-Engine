// Copying a rectangle from one texture to another, or within one.
#pragma once

#include "surface.hpp"

namespace nue::legacy::raster::software {

// Both rectangles lie inside level 0, and either both textures have colours or both are depth buffers. Same size and format: the bytes as they are. Otherwise every pixel of `to_area` takes what is at its
// centre in `from_area`, the nearest texel or four of them; nothing from outside the rectangle comes in. Depth is never mixed.
void copy_area(Surface& to, const Rect& to_area, const Surface& from, const Rect& from_area, Filter filter);

}  // namespace nue::legacy::raster::software
