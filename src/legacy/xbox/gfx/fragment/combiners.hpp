// The register combiners as a shader.
#pragma once
#include "fragment/flags.hpp"
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx::frag {

// `textures`: what the four texture stages gave. The colour of the fragment, 0 to 1.
Val combine(Writer& w, const Flags& flags, const std::array<Val, 4>& textures);
// How much of the fragment's own colour the fog leaves, 0 to 1.
Val fog_factor(Writer& w, FogCurve curve);

}  // namespace nue::legacy::xbox::gfx::frag
