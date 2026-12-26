// The window of a title that draws through create_bgfx_gpu(): takes each finished picture from the title's thread and shows it from the thread bgfx belongs to.
//
//   prepare_bgfx();                                              // before bgfx starts
//   nue_gfx_create(... NUE_RENDERER_VULKAN, NUE_GFX_VSYNC | NUE_GFX_SINGLE_THREADED ...);
//   auto screen = BgfxScreen::create();
//   auto gpu = create_bgfx_gpu({screen->sink(), log});
//   while (running) { pump events; screen->show(10, width, height); }      // this thread: waits up to 10 ms for a picture
//   screen->close();                                             // then stop the title, and only then destroy gpu, screen and bgfx
#pragma once
#include "nue_legacy/d3d11x/bgfx_gpu.hpp"

namespace nue::d3d11x {

void prepare_bgfx(bool validation = false);                      // options of <bgfx/nue_d3d.h> that the layer needs; `validation`: Vulkan's layer, for development

class BgfxScreen {
public:
    // On the thread that started bgfx, which must render on it too. `frame` ends bgfx's frame; default bgfx::frame. Null: `why` says why not.
    static std::unique_ptr<BgfxScreen> create(std::function<void()> frame = {}, std::string* why = nullptr);
    ~BgfxScreen();
    BgfxScreen(const BgfxScreen&) = delete;
    BgfxScreen& operator=(const BgfxScreen&) = delete;

    // For BgfxGpuDesc::present. Copies the picture on the GPU and returns; waits only when the one before was not taken by show() yet.
    std::function<void(bgfx::nue::d3d::Texture*, uint32_t)> sink();
    // bgfx's thread. Fits the picture into a back buffer of that size, with black bars where the shape differs. 0 x 0 (no window now): the picture is dropped.
    bool show(int32_t wait_ms, uint32_t width, uint32_t height);  // false: there was no picture
    void close();                                                 // any thread: nobody waits any more

private:
    BgfxScreen();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::d3d11x
