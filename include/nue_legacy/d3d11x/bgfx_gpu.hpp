// The renderer for output: Level B over NUE's own bgfx (<bgfx/nue_d3d.h>). Target nue::legacy_d3d11x_bgfx. The host program opens bgfx first and closes it after the
// adapter is gone; the picture reaches a window through `present`: bgfx_screen.hpp does that.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include <functional>
#include <memory>
#include <string>

namespace bgfx::nue::d3d { struct Texture; }

namespace nue::d3d11x {

struct BgfxGpuDesc {
    std::function<void(bgfx::nue::d3d::Texture* image, uint32_t interval)> present;   // after the frame's work was submitted, on the title's thread. Not a Shared texture: copy it to show it
    std::function<void(const std::string&)> log;
    uint32_t max_uniform_range = 65536;   // constant buffers larger than this, or than the device allows, are read as storage buffers
    bool read_while_written = false;      // compute shaders read textures they also write, as on the console: titles make the levels of a texture like that. false: they read nothing, as on the PC
};

class BgfxGpu : public Gpu {
public:
    virtual bgfx::nue::d3d::Texture* native(ResourceId r) const = 0;                  // null: a buffer, a staging texture or nothing
};

// Null when bgfx is not running on a renderer that can do it; `why` says so.
std::unique_ptr<BgfxGpu> create_bgfx_gpu(BgfxGpuDesc desc = {}, std::string* why = nullptr);

}  // namespace nue::d3d11x
