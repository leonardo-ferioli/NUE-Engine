// GX2: the library gx2 over the processor that executes its command packets (latte.hpp), which draws through the Gpu interface of Direct3D 11.X (Level B): NullGpu in
// tests, NUE's bgfx for output.
#pragma once
#include "nue_legacy/wiiu/bridge/runtime.hpp"
#include "nue_legacy/wiiu/gfx/latte.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::wiiu {

struct GfxDesc {
    d3d11x::Gpu* gpu = nullptr;
    uint32_t scale = 1;
    double refresh = 59.94;
    std::function<void(d3d11x::ResourceId image, uint32_t width, uint32_t height)> show_gamepad;       // the second screen. Absent: nobody sees it
};
class Gfx {
public:
    static std::unique_ptr<Gfx> create(Runtime& runtime, const GfxDesc& desc);              // adds gx2, tcl, tve, avm, dc, dmae
    virtual ~Gfx() = default;
    virtual latte::Processor& processor() = 0;
};

}  // namespace nue::legacy::wiiu
