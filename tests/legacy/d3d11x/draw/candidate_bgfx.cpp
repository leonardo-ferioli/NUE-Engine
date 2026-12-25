// NUE's bgfx on Vulkan without a window.
#include "draw/candidate.hpp"
#include "nue_legacy/d3d11x/bgfx_gpu.hpp"
#include <bgfx/bgfx.h>
#include <bgfx/nue_d3d.h>
#include <cstdio>
#include <cstdlib>

namespace d3d11x_test {
bool Candidate::open(std::string* why) {
    bgfx::nue::d3d::Options o;
    o.validation = std::getenv("NUE_D3D11X_VALIDATION") != nullptr;
    o.robustBuffers = true;
    o.minimumLimits = std::getenv("NUE_D3D11X_MINIMUM") != nullptr;     // the least a phone may have
    bgfx::nue::d3d::setOptions(o);
    bgfx::renderFrame();   // this thread renders
    bgfx::Init i;
    i.type = bgfx::RendererType::Vulkan;
    i.fallback = false;
    i.swapChain.width = i.swapChain.height = 0;
    if (!bgfx::init(i)) { *why = "bgfx does not start on Vulkan"; return false; }
    if (!bgfx::nue::d3d::getCaps().supported) { *why = bgfx::nue::d3d::getCaps().reason; bgfx::shutdown(); return false; }
    return true;
}
const char* Candidate::name() const { return "NUE's bgfx (Vulkan)"; }
bool Candidate::strict() const { return true; }
nue::d3d11x::Gpu& Candidate::fresh(std::function<void(const std::string&)> log) {
    const char* r = std::getenv("NUE_D3D11X_UNIFORM_RANGE");   // 16: every constant buffer as a storage buffer
    gpu_ = nue::d3d11x::create_bgfx_gpu({[](bgfx::nue::d3d::Texture*, uint32_t) { bgfx::frame(); }, std::move(log), r ? uint32_t(std::atoi(r)) : 65536}); return *gpu_; }
void Candidate::done() { gpu_.reset(); bgfx::frame(); }
void Candidate::close() {
    bgfx::nue::d3d::Stats s{};
    bgfx::nue::d3d::getStats(&s);
    if (bgfx::nue::d3d::validationActive()) std::printf("validation layer: %u errors\n", s.validationErrors);
    if (s.validationErrors) std::exit(1);
    bgfx::shutdown();
}
}
