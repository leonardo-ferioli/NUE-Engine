// The texture unit of a stage: coordinates in, channels out. What a sampler of today does not have is done here: texels as coordinates, borders in the texture, the
// colour key and the comparison of depths before the linear filter, the kernels, sixteen bits as two channels.
#pragma once
#include "fragment/flags.hpp"
#include "fragment/texel.hpp"

namespace nue::legacy::xbox::gfx::frag {

struct Lookup {
    Val at;                                                         // three coordinates; the third is 0 where a program has only two
    bool direction = false;                                         // into a cube
    Val reference;                                                  // the depth that a depth texture is compared with, in the units of its numbers
};
// With the colour key done: it changes the bytes, or kills the fragment.
Texel read_texture(Writer& w, const Stage& stage, uint32_t number, const Lookup& lookup);

}  // namespace nue::legacy::xbox::gfx::frag
