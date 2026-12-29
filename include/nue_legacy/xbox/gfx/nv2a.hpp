// The graphics chip of the Xbox, NV2A, as a device on the console's bus: registers, instance memory, the FIFO that reads the pushbuffer, the 3D and 2D classes, the
// display. The console's Direct3D 8 is part of the game and speaks to these registers.
//
//   auto renderer = nue::d3d11x::create_bgfx_gpu({...});            // or a NullGpu, which hashes what it is asked and draws nothing
//   gfx::Nv2a gpu(bridge, *renderer);
//   bridge.attach(kGfxBase, kGfxSize, gpu);
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include "nue_legacy/xbox/device.hpp"

#include <memory>
#include <span>

namespace nue::legacy::xbox::gfx {

class Renderer;                                                     // kelvin/state.hpp, inside the module

struct GfxConfig {
    // true: the FIFO runs on a thread of the chip, as on the console, and that thread is the only one that calls the renderer. false: inside the store that starts it, on
    // the processor's thread, which gives the same result every time.
    bool threaded = true;
    uint32_t refresh = 60;                                          // vertical blanks per second
};

class Nv2a final : public Device {
public:
    Nv2a(DeviceHost& host, nue::d3d11x::Gpu& gpu, GfxConfig config = {});
    Nv2a(DeviceHost& host, Renderer& renderer, GfxConfig config = {});      // inside the module: a renderer of the caller's, as the tests of the front end have
    ~Nv2a() override;
    uint32_t read(uint32_t offset, uint32_t bytes) override;
    void write(uint32_t offset, uint32_t bytes, uint32_t value) override;

    // AvSetDisplayMode, from the kernel: the picture that PCRTC's start address points to. Width 0: nothing is shown.
    void set_display(uint32_t width, uint32_t height, uint32_t pitch, uint32_t format);
    void set_refresh(uint32_t hertz);                               // vertical blanks per second of the mode: 50 or 60
    // One method after the other to a class, without FIFO and guest: tests, and the replay of a trace. `words` as in a pushbuffer. Subchannel 0 is the 3D class until
    // the words bind something else; without a table of handles, method 0 takes the number of a class and an object that is not there means all of RAM. Nothing stops the
    // words: a software interrupt is raised and a flip stall passes. Returns when they were done.
    void run(std::span<const uint32_t> words);
    // Waits until the chip has done everything it was given: until get has reached put, or until a stop that the game has to end (a flip, an interrupt it acknowledges).
    void finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::gfx
