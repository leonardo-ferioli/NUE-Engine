// The graphics of a PlayStation 4 title: libSceVideoOut and libSceGnmDriver. The console has no graphics API: a title writes the command stream of its GPU (PM4 packets)
// and hands over shaders in the GPU's machine code (GCN). This layer interprets the stream and draws through the Level B of Direct3D 11.X (nue_legacy/d3d11x/gpu.hpp).
//
//   auto screen = nue::d3d11x::BgfxScreen::create(...);                        a window: docs/LEGACY_D3D11X.md, "A title with a window"
//   auto gpu = nue::d3d11x::create_bgfx_gpu({.present = screen->sink()}, &why);
//   nue::legacy::ps4::add_graphics({.gpu = gpu.get()});                         before load_module
//   ...
//   nue::legacy::ps4::stop_graphics();                                          the title has ended; then destroy gpu and screen
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace nue::legacy::ps4 {

struct GraphicsConfig {
    nue::d3d11x::Gpu* gpu = nullptr;                     // null: the title runs and nothing is drawn (d3d11x::NullGpu does the same and hashes the calls)
    std::function<void(const std::string&)> log;         // what is missing, once each. Null: NUE's log
    uint32_t width = 1920, height = 1080;                // the television the title sees (sceVideoOutGetResolutionStatus)
    double refresh = 59.94;                              // flips and vertical blanks. 0: as fast as the title goes (tests)
    bool processor_thread = true;                        // the command processor has a thread of its own; false: submissions run on the caller's (tests)
};
void add_graphics(const GraphicsConfig& config);
void stop_graphics();                                    // waits for what was submitted, wakes whoever waits for a flip

}  // namespace nue::legacy::ps4
