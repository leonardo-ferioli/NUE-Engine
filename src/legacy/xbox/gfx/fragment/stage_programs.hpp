// The programs of the four texture stages: each turns the coordinates of its stage, and what earlier stages read, into the color of a texture register.
#pragma once
#include "fragment/flags.hpp"
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx::frag {

struct Stages {
    std::array<Val, 4> color;                                       // the texture registers of the combiners
    Val depth;                                                      // of DotDepth, in the units of the depth buffer; no id without it
};
Stages run_stages(Writer& w, const Flags& flags);

}  // namespace nue::legacy::xbox::gfx::frag
