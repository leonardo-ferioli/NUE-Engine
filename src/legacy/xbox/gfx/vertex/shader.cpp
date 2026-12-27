// Package xbox-gfx-vertex writes these.
#include "interface.hpp"

namespace nue::legacy::xbox::gfx {

Key vertex_key(const KelvinState&, uint32_t attributes) { return Key(1, attributes); }
nue::d3d11x::TranslatedShader vertex_shader(const Key&) {
    nue::d3d11x::TranslatedShader s;
    s.kind = nue::d3d11x::dxbc::ShaderKind::Vertex;
    return s;
}
void vertex_constants(const KelvinState&, const TargetSize&, Constants& out) { out.clear(); }

}  // namespace nue::legacy::xbox::gfx
