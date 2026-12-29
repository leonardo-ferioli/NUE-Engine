// What both kinds of shader have in common: from the chip's results to the outputs that the rasteriser of Direct3D 11 and the fragment shader take.
#pragma once
#include "vertex/code.hpp"
#include "vertex/flags.hpp"

namespace nue::legacy::xbox::gfx::vtx {

struct Results {
    // Pixels of the surface with y down in x and y; depth in units of the depth buffer in z; in w what perspective divides by. x and y are divided already. z of the fixed
    // function is still to be divided, z of a program is not: `depth_divided` says which.
    Val position;
    bool depth_divided = false;
    Val diffuse, specular, back_diffuse, back_specular;
    Val fog_distance;                                               // only with fog on
    Val point_size;
    std::array<Val, 4> texture;
};

// The divisor as the chip keeps it: never nearer to 0 than 2^-64, never beyond 2^64. What is below 0 stays below, but 0 itself counts as above, whatever its sign.
Val divisor(Val w);

void finish(Code& code, const Flags& flags, const Results& results);

}  // namespace nue::legacy::xbox::gfx::vtx
