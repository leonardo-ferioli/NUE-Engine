// NUE's renderer as a raster::Device: the module nue_legacy_raster_bgfx, over the submodule third_party/nue_bgfx. Pixel programs become SPIR-V, written by the module itself, in bgfx's shader container.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <memory>

namespace nue::legacy::raster {

struct BgfxOptions {
    void* window = nullptr;                // native window (HWND, X11 Window, wl_surface, ANativeWindow, CAMetalLayer); null: no window, present() draws nothing (tests)
    void* display = nullptr;               // X11 Display or wl_display
    bool wayland = false;
    uint32_t width = 0, height = 0;        // of the window, in pixels
    bool vsync = true;
    bool external_init = false;            // bgfx is already initialised by nue_gfx: the device neither starts nor stops it
    const char* renderer = nullptr;        // "vulkan", "d3d11", "opengl", "metal"; null: bgfx's choice
};
// Null with a line in the log when bgfx cannot start.
std::unique_ptr<Device> create_bgfx_device(const BgfxOptions& options);

}  // namespace nue::legacy::raster
