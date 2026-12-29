// The end of a fragment: the alpha test, and the depth where the shader has to write it.
#pragma once
#include "fragment/flags.hpp"
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx::frag {

void alpha_test(Writer& w, uint32_t function, Val color);
// `depth` in the units of the depth buffer. 0 to 1.
Val written_depth(Writer& w, Val depth, bool fractions);

}  // namespace nue::legacy::xbox::gfx::frag
