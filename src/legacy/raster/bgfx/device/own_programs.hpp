// The programs that the device needs for itself, built as a layer builds its own. They read texture 0, and constants that say from where to where (each a rectangle: left, top, width, height).
#pragma once

#include "nue_legacy/raster/program.hpp"

namespace nue::legacy::raster::gpu {

enum class Own : uint8_t {
    constant,              // constant 0
    copy_point,            // the rectangle of constant 1, stretched over that of constant 0
    copy_linear,
    present,               // the same with the texture's filter, by the coordinates of the vertices: in a window nobody says where the rows begin
    depth_to_words,        // a depth buffer as numbers of 24 bits in red, green and blue
    words_to_depth,        // and back, stretched as in copy_point
    words_to_stencil,      // the same places, without the pixels whose alpha lacks the bit in constant 2
    count
};
PixelProgram own_program(Own which);

}  // namespace nue::legacy::raster::gpu
