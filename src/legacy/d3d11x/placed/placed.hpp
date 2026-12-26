#pragma once
#include "device/slots.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <atomic>
#include <map>
#include <mutex>

namespace nue::d3d11x {

struct Placed {
    ResourceId id;
    ResourceDesc desc;
    std::byte* memory = nullptr;
    tiling::Layout layout;                          // textures
    std::vector<std::byte> last;                    // small buffers: what the renderer has
    std::vector<uint64_t> sums;                     // the others: of samples of each subresource
    uint64_t seen = 0;                              // the generation of the memory that was looked at last
    std::atomic<bool> gpu_owned{false};             // targets, and what the GPU has written: the memory does not matter any more
    std::atomic<uint32_t> depth_view{0};
};
struct Reads { std::vector<uint8_t> constants, resources; };   // slots a shader reads

struct PlacedGpu::Impl {
    Impl(Gpu& g, std::function<void(const std::string&)> l) : gpu(g), log(std::move(l)) {}
    Gpu& gpu;
    std::function<void(const std::string&)> log;
    Slots<std::shared_ptr<Placed>> placed;
    Slots<uint32_t> view_resource;
    Slots<Reads> shaders;
    std::atomic<uint64_t> generation{1};
    std::atomic<uint32_t> alive{0}, input_buffers{0};   // placed resources; those that are vertex or index buffers
    std::mutex depth_mutex;
    std::map<uintptr_t, std::shared_ptr<Placed>> depth;   // placed depth textures by the address of the memory
    std::vector<std::byte> rows;
    PlacedStats stats;

    Placed* find(ResourceId r) const { if (!r) return nullptr; const auto* p = placed.get(r.id); return p ? p->get() : nullptr; }
    Placed* find(ViewId v) const { const uint32_t* r = v ? view_resource.get(v.id) : nullptr; return r && *r ? find(ResourceId{*r}) : nullptr; }
    void read(Placed* p) { if (p && !p->gpu_owned.load(std::memory_order_relaxed)) refresh(*p); }
    void written(Placed* p) { if (p) p->gpu_owned = true; }
    void stage(const StageState& s);
    void before_draw(const PipelineState& s, bool indexed);
    void before_dispatch(const PipelineState& s);

    // upload.cpp
    void refresh(Placed& p);
    void refresh_small_buffer(Placed& p);
    void refresh_samples(Placed& p);
    void upload_texture(Placed& p, uint32_t subresource);
};

}  // namespace nue::d3d11x
