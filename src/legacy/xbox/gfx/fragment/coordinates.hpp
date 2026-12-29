// From what a texture stage computes to what a sampler of today takes: the chip lets every program read every kind of texture.
#pragma once
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx::frag {

// A direction for a cube map. One without a length reads the first texel of the first face on the console.
Val cube_direction(Val v);
// Two coordinates of a plane, for a cube map: they lie on the first face, and repeat there.
Val plane_on_cube(Val at);
// A direction into a cube map whose faces have border texels around them: the picture is moved into its part of the face. `scale` and `offset` are those of a flat texture.
Val inside_border(Val direction, Val scale, Val offset);
// A direction, for a texture that is no cube map: the coordinates on the face that it meets, from -1 to 1. The third component is 0.
Val cube_on_plane(Val direction);

}  // namespace nue::legacy::xbox::gfx::frag
