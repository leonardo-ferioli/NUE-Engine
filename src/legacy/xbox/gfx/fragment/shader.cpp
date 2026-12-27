// Package xbox-gfx-fragment writes these.
#include "interface.hpp"

namespace nue::legacy::xbox::gfx {

Key fragment_key(const KelvinState&) { return Key(1, 0u); }
nue::d3d11x::TranslatedShader fragment_shader(const Key&) { return {}; }
void fragment_constants(const KelvinState&, const TargetSize&, Constants& out) { out.clear(); }

}  // namespace nue::legacy::xbox::gfx
