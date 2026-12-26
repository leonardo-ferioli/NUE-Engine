// The parts of the graphics layer and what they see of each other. Public types: include/nue_legacy/ps4/gfx/*.hpp.
//
//   video/    libSceVideoOut: display buffers, flips, vertical blanks                 calls Presenter; trigger_event of the bridge's services
//   driver/   libSceGnmDriver: submissions, packets written into the title's buffers  calls CommandProcessor and video::flip_from_gpu
//   pm4/      the command processor                                                   calls Backend
//   render/   the backend: state, resources, shaders, draws over d3d11x::Gpu          is Backend and Presenter; calls gcn
//   gcn/      shaders (a target of its own, nue_legacy_ps4_gcn)
#pragma once
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/gfx/command_processor.hpp"
#include "nue_legacy/ps4/gfx/gfx.hpp"

#include <memory>

namespace nue::legacy::ps4::gfx {

// A buffer the title registered for the display: memory of its own, written by its code (linear) or by the GPU (tiled).
struct DisplayBuffer { uint64_t address = 0; uint32_t width = 0, height = 0, pitch = 0, pixel_format = 0; bool linear = false; };
class Presenter {
public:
    virtual ~Presenter() = default;
    // On the display's thread, or on the one that flips when the display has no beat (GraphicsConfig::refresh 0); it may come in the middle of a draw of the command processor's
    // thread, and waits for it (render/render.hpp, "Threads"). Shows what the GPU drew at that address, if it drew there, else what is in the memory.
    virtual void present(const DisplayBuffer& buffer) = 0;
    virtual void forget(const DisplayBuffer& buffer) = 0;                      // it was unregistered
};

struct Parts {                                           // one of each, made by add_graphics
    GraphicsConfig config;
    std::unique_ptr<gpu::Backend> backend;
    Presenter* presenter = nullptr;                      // the same object as the backend
    std::unique_ptr<gpu::CommandProcessor> processor;
};
Parts& parts();
void log_once(const std::string& what);

// render/backend.cpp
struct Renderer { std::unique_ptr<gpu::Backend> backend; Presenter* presenter; };
Renderer create_renderer(const GraphicsConfig& config);

// video/
void add_video();                                        // the library
void stop_video();                                       // nobody waits for a flip any more
// A flip that came with a command stream (sceGnmSubmitAndFlipCommandBuffers): on the processor's thread, when the drawing before it was submitted.
void flip_from_gpu(int32_t handle, int32_t buffer, uint32_t mode, int64_t argument);
bool flip_is_pending(int32_t handle, int32_t buffer);    // for sceGnmInsertWaitFlipDone

// driver/
void add_driver();

}  // namespace nue::legacy::ps4::gfx
