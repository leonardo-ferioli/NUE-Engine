// The Direct3D 11.X libraries of the console (d3d11_x.dll, xg_x.dll) for a title that runs on legacy_xone. Target nue::legacy_d3d11x_xone, built when both layers
// are. The host program chooses the renderer:
//
//   auto gpu = nue::d3d11x::create_bgfx_gpu({...});            // or NullGpu: nothing is drawn, everything else works
//   nue::d3d11x::xone::HostDesc host;
//   host.gpu = gpu.get();
//   nue::d3d11x::xone::install(host);                          // before load_image(): the imports are bound to it
//
// docs/LEGACY_D3D11X.md, "The console's interface".
#pragma once
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include <functional>

namespace nue::d3d11x::xone {

struct HostDesc {
    Gpu* gpu = nullptr;                                         // belongs to the host, which keeps it until uninstall()
    bool probe = false;                                         // development: what is missing is logged once and returns 0 instead of stopping the title
    uint32_t refresh = 60;                                      // Hz of the screen the title believes in: presenting with interval N takes N of its periods. 0: no waiting
    std::function<void(const std::string&)> log;                // default: NUE's log
    HoldMemory hold_memory;                                     // for titles that give memory back while they draw (legacy_xone: hold_memory of system.hpp)
};
bool install(const HostDesc& host);                             // false: no renderer, or installed already
void uninstall();                                               // the title does not run any more

struct Stats { uint64_t frames = 0, draws = 0, dispatches = 0, lists = 0, rejected = 0, constant_uploads = 0, texture_uploads = 0, uploaded_bytes = 0, checks = 0; };
Stats stats();                                                  // any thread

}  // namespace nue::d3d11x::xone
