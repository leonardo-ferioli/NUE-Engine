// Puts the graphics together (module.hpp).
#include "module.hpp"

#include "nue/core.h"

#include <mutex>
#include <set>

namespace nue::legacy::ps4 {
namespace gfx {

Parts& parts() { static auto* p = new Parts; return *p; }

void log_once(const std::string& what) {
    static std::mutex mutex;
    static auto* said = new std::set<std::string>;
    { std::lock_guard lock(mutex); if (!said->insert(what).second) return; }
    if (parts().config.log) parts().config.log(what);
    else NUE_LOGW("ps4.gfx", "%s", what.c_str());
}

}  // namespace gfx

void add_graphics(const GraphicsConfig& config) {
    gfx::Parts& p = gfx::parts();
    p.config = config;
    gfx::Renderer renderer = gfx::create_renderer(config);
    p.backend = std::move(renderer.backend);
    p.presenter = renderer.presenter;
    gpu::ProcessorConfig processor;
    processor.backend = p.backend.get();
    processor.thread = config.processor_thread;
    processor.interrupt = [](uint32_t queue) { services().trigger_event(queue ? queue : 0x40, kFilterGraphics, 0, 0); };         // 0x40: the end of the draw queue's pipe
    p.processor = gpu::create_command_processor(processor);
    gfx::add_video();
    gfx::add_driver();
}

void stop_graphics() {
    gfx::Parts& p = gfx::parts();
    gfx::stop_video();
    p.processor.reset();                                 // waits for what was submitted
    p.presenter = nullptr;
    p.backend.reset();
}

}  // namespace nue::legacy::ps4
