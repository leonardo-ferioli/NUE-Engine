#pragma once
#include "device/slots.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <atomic>
#include <map>
#include <mutex>

namespace nue::d3d11x {

// A depth texture in the renderer. Titles draw depth through one texture and read it through another in the same memory: both have this one.
struct DepthTwin {
    ResourceId id;                                  // from kDepthTwins up: it may outlive the texture it was made for, whose own number is then given to something else
    ResourceDesc desc;
    std::byte* memory = nullptr;
    tiling::Layout layout;
    uint32_t users = 0;                             // under depth_mutex, like the next one
    std::vector<uint32_t> views;                    // that clears can go through
};
inline constexpr uint32_t kDepthTwins = 0x80000;

struct Placed {
    ResourceId id;
    ResourceDesc desc;
    std::byte* memory = nullptr;
    tiling::Layout layout;                          // textures
    std::vector<std::byte> last;                    // small buffers: what the renderer has
    std::vector<uint64_t> sums;                     // the others: of samples of each subresource
    std::vector<uint8_t> blank;                     // of each subresource: there, but nothing in it
    std::vector<uint64_t> looked;                   // of each blank one: where the next look for something in it begins
    uint32_t first_level = 0;                       // the finest level with something in it; under views_mutex, like the next one
    std::vector<std::pair<ViewId, ViewDesc>> views; // that shaders read, as the game made them
    uint64_t seen = 0;                              // the generation of the memory that was looked at last
    std::atomic<bool> gpu_owned{false};             // targets, and what the GPU has written: the memory does not matter any more
    std::shared_ptr<DepthTwin> depth;
};
struct Reads { std::vector<uint8_t> constants, resources; };   // slots a shader reads

struct PlacedGpu::Impl {
    Impl(Gpu& g, std::function<void(const std::string&)> l) : gpu(g), log(std::move(l)) {}
    Gpu& gpu;
    std::function<void(const std::string&)> log;
    HoldMemory hold;
    Slots<std::shared_ptr<Placed>> placed;
    Slots<uint32_t> view_resource;
    Slots<Reads> shaders;
    std::atomic<uint64_t> generation{1};
    std::atomic<uint32_t> alive{0}, input_buffers{0};   // placed resources; those that are vertex or index buffers
    std::mutex depth_mutex;
    std::multimap<uintptr_t, std::shared_ptr<DepthTwin>> depth;   // by the address of the memory. Several: titles use the same fast memory for one target after another
    std::vector<uint32_t> free_twins;
    uint32_t next_twin = kDepthTwins;
    std::mutex views_mutex;
    std::vector<std::byte> rows;
    PlacedStats stats;

    Placed* find(ResourceId r) const { if (!r) return nullptr; const auto* p = placed.get(r.id); return p ? p->get() : nullptr; }
    Placed* find(ViewId v) const { const uint32_t* r = v ? view_resource.get(v.id) : nullptr; return r && *r ? find(ResourceId{*r}) : nullptr; }
    ResourceId twin(ResourceId r) const { const Placed* p = find(r); return p && p->depth ? p->depth->id : r; }   // what the renderer calls it
    bool share_depth(Placed& p, const ResourceDesc& d);
    void leave_depth(Placed& p);
    void read(Placed* p) { if (p && !p->gpu_owned.load(std::memory_order_relaxed)) refresh(*p); }
    void written(Placed* p) { if (!p) return; p->gpu_owned = true; if (p->first_level) show_from(*p, 0); }
    void stage(const StageState& s);
    void before_draw(const PipelineState& s, bool indexed);
    void before_dispatch(const PipelineState& s);

    // upload.cpp
    void refresh(Placed& p);
    void refresh_small_buffer(Placed& p);
    void refresh_samples(Placed& p);
    bool still_blank(Placed& p, uint32_t subresource, const std::byte* memory, uint64_t bytes);
    void choose_level(Placed& p);
    void show_from(Placed& p, uint32_t level);
    bool make_view(const Placed& p, ViewId id, ViewDesc d);     // without the levels before first_level. Both under views_mutex: other threads make views meanwhile
    void untile(const Placed& p, uint32_t subresource);
    void upload_texture(Placed& p, uint32_t subresource);       // from `rows`
    template <typename F> bool holding(const std::byte* memory, uint64_t bytes, F&& use) {      // false: not there now, what the renderer has stays
        if (!hold) { use(); return true; }
        const bool there = hold(memory, bytes, [&] { use(); });
        if (!there) ++stats.absent;
        return there;
    }
};

}  // namespace nue::d3d11x
