// The PICA200 with its fill and transfer engines and both screens, behind the interface of parts.hpp.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include "nue_legacy/n3ds/parts.hpp"

#include <memory>

namespace nue::legacy::n3ds {

// Draws on the processor of the host, pixel by pixel, the same everywhere: what tests compare, and what the other one is checked against.
std::unique_ptr<GpuDevice> create_software_gpu();
// Draws through NUE's renderer. `scale`: device pixels for each of the console's.
struct GpuOptions { uint32_t scale = 1; bool vertex_shaders_on_gpu = true; };
std::unique_ptr<GpuDevice> create_gpu(d3d11x::Gpu& renderer, const GpuOptions& options);

// The picture of a screen as the player sees it, turned upright: 400 x 240 or 320 x 240, R G B A bytes. Of the software one, for tests.
std::vector<uint32_t> screen_picture(GpuDevice& gpu, Screen screen);

}  // namespace nue::legacy::n3ds
