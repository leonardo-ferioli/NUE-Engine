// Package xbox-gfx-draw writes this.
#include "interface.hpp"

namespace nue::legacy::xbox::gfx {
namespace {
class NoDrawings final : public Renderer {
public:
    void clear(const KelvinState&, uint32_t) override {}
    void draw(const KelvinState&, const Batch&) override {}
    void blit(const Blit&) override {}
    void reset_pixel_count() override {}
    void report(uint32_t) override {}
    void finish() override {}
    void present(const Picture&) override {}
};
}  // namespace

std::unique_ptr<Renderer> make_renderer(nue::d3d11x::Gpu&, DeviceHost&) { return std::make_unique<NoDrawings>(); }

}  // namespace nue::legacy::xbox::gfx
