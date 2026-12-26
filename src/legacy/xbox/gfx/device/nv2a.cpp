#include "nue_legacy/xbox/gfx/nv2a.hpp"

namespace nue::legacy::xbox::gfx {

// package xbox-gfx-chip
struct Nv2a::Impl { DeviceHost& host; nue::d3d11x::Gpu& gpu; GfxConfig config; };
Nv2a::Nv2a(DeviceHost& host, nue::d3d11x::Gpu& gpu, GfxConfig config) : impl_(new Impl{host, gpu, config}) {}
Nv2a::~Nv2a() = default;
uint32_t Nv2a::read(uint32_t, uint32_t) { return 0; }
void Nv2a::write(uint32_t, uint32_t, uint32_t) {}
void Nv2a::set_display(uint32_t, uint32_t, uint32_t, uint32_t) {}
void Nv2a::run(std::span<const uint32_t>) {}
void Nv2a::finish() {}

}  // namespace nue::legacy::xbox::gfx
