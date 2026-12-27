// Package xbox-gfx-texture writes this.
#include "interface.hpp"

namespace nue::legacy::xbox::gfx {
namespace {
class NoTextures final : public TextureCache {
public:
    Bound bind(const KelvinState&, unsigned) override { return {}; }
    void changed(uint32_t, uint32_t) override {}
    void end_frame() override {}
};
}  // namespace

std::unique_ptr<TextureCache> make_texture_cache(nue::d3d11x::Gpu&, PhysicalMemory&, SurfaceSource*, Ids&) { return std::make_unique<NoTextures>(); }

}  // namespace nue::legacy::xbox::gfx
