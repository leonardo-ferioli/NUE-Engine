// The RSX: cellGcmSys and the kernel's side of it, and the processor that reads the command buffer. It draws through the Gpu interface of Direct3D 11.X (Level B):
// NullGpu in tests, NUE's bgfx for output. The processor itself (rsx.hpp) knows no guest and is tested alone.
#pragma once
#include "nue_legacy/ps3/bridge/runtime.hpp"
#include "nue_legacy/ps3/gfx/rsx.hpp"

#include <memory>

namespace nue::legacy::ps3 {

struct GfxDesc { d3d11x::Gpu* gpu = nullptr; uint32_t width = 1280, height = 720; double refresh = 59.94; uint32_t scale = 1; };
class Gfx {
public:
    static std::unique_ptr<Gfx> create(Runtime& runtime, const GfxDesc& desc);      // adds cellGcmSys, cellResc, the video half of cellVideoOut, system calls 666-677
    virtual ~Gfx() = default;
    virtual rsx::Processor& processor() = 0;
};

}  // namespace nue::legacy::ps3
