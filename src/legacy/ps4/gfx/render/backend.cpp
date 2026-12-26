// gfx/render: what the command stream asks for, over d3d11x::Gpu. Packages ps4-gfx-render-draw, ps4-gfx-render-state, ps4-gfx-render-resources. Until they are written nothing is drawn, and what
// the title waits for happens at once.
#include "render/render.hpp"

#include <cstring>

namespace nue::legacy::ps4::gfx {
namespace {

class NoDrawing final : public gpu::Backend, public Presenter {
public:
    void draw(const gpu::Registers&, const gpu::DrawCall&) override { missing("draws are not written yet"); }
    void dispatch(const gpu::Registers&, uint32_t, uint32_t, uint32_t) override { missing("dispatches are not written yet"); }
    void dispatch_indirect(const gpu::Registers&, uint64_t) override { missing("dispatches are not written yet"); }
    void at_end(uint64_t address, uint64_t value, uint32_t bytes, std::function<void()> then) override {
        if (bytes) std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(address)), &value, bytes);
        if (then) then();
    }
    void copy(uint64_t to, uint64_t from, uint64_t bytes) override { std::memmove(reinterpret_cast<void*>(static_cast<uintptr_t>(to)), reinterpret_cast<const void*>(static_cast<uintptr_t>(from)), size_t(bytes)); }
    void fill(uint64_t to, uint32_t value, uint64_t bytes) override { for (uint64_t i = 0; i + 4 <= bytes; i += 4) std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(to + i)), &value, 4); }
    void memory_changed(uint64_t, uint64_t) override {}
    void submitted() override {}
    void missing(const std::string& what) override { log_once(what); }
    void present(const DisplayBuffer&) override {}
    void forget(const DisplayBuffer&) override {}
};

}  // namespace

Renderer create_renderer(const GraphicsConfig&) {
    auto r = std::make_unique<NoDrawing>();
    Presenter* presenter = r.get();
    return {std::move(r), presenter};
}

}  // namespace nue::legacy::ps4::gfx
