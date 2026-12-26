#pragma once
#include "device/slots.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <algorithm>
#include <array>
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
inline constexpr uint32_t kSmall = 65536;           // buffers up to this size are compared whole

struct Placed {
    // What every draw looks at comes first.
    std::byte* memory = nullptr;
    uint64_t seen = 0;                              // the generation of the memory that was looked at last
    uint64_t picture = 0;                           // textures: the picture they were looked at in,
    uint32_t steady = 0;                            // and how many times they were the same
    bool pending = false;                           // something may have changed since they were looked at
    std::atomic<bool> gpu_owned{false};             // targets, and what the GPU has written: the memory does not matter any more
    bool small = false;                             // a buffer that is compared whole
    ResourceId id;
    ResourceDesc desc;
    tiling::Layout layout;                          // textures
    std::vector<std::byte> last;                    // small buffers: what the renderer has
    std::vector<uint64_t> sums;                     // the others: of samples of each subresource
    std::vector<uint8_t> blank;                     // of each subresource: there, but nothing in it
    std::vector<uint64_t> looked;                   // of each blank one: where the next look for something in it begins
    uint32_t first_level = 0;                       // the finest level with something in it; under views_mutex, like the next one
    std::vector<std::pair<ViewId, ViewDesc>> views; // that shaders read, as the game made them
    uint64_t bytes = 0;                             // of the memory
    std::shared_ptr<DepthTwin> depth;
};
struct Reads { std::vector<uint8_t> constants, resources; };   // slots a shader reads

struct PlacedGpu::Impl {
    Impl(Gpu& g, std::function<void(const std::string&)> l) : gpu(g), log(std::move(l)) {}
    Gpu& gpu;
    std::function<void(const std::string&)> log;
    HoldMemory hold;
    Slots<std::shared_ptr<Placed>> placed;
    struct ViewOf { uint32_t resource = 0; Placed* placed = nullptr; };       // a resource stays for as long as it has views
    Slots<ViewOf> view_resource;
    std::array<uint64_t, kStages> looked{};         // the generation when the resources of a stage were looked at; 0: every time
    Slots<Reads> shaders;
    // The memory's generation goes up with each change. The last ranges are remembered, so that resources elsewhere need no look.
    enum class What : uint8_t { All, Buffers, Range };
    enum class Touch : uint8_t { None, Perhaps, Named };    // Named: by a range that is about this resource and little else
    struct Range { uint64_t generation = 0; uintptr_t from = 0, to = 0; };
    std::atomic<uint64_t> generation{1}, all_changed{1}, buffers_changed{1}, range_changed{1};     // the first is written last; the others: the generation of the last one
    std::mutex change_mutex;                                // for writing those, and of the next two
    uint64_t range_count = 0;
    std::array<Range, 256> ranges;
    void change(What what, uintptr_t from = 0, uintptr_t to = 0);
    Touch touched(const Placed& p);                         // since p.seen
    std::atomic<uint32_t> alive{0}, input_buffers{0};   // placed resources; those that are vertex or index buffers
    std::mutex depth_mutex;
    std::multimap<uintptr_t, std::shared_ptr<DepthTwin>> depth;   // by the address of the memory. Several: titles use the same fast memory for one target after another
    std::vector<uint32_t> free_twins;
    uint32_t next_twin = kDepthTwins;
    std::mutex views_mutex;
    std::vector<std::byte> rows;
    uint64_t picture = 1;                           // goes up with each present
    PlacedStats stats;

    Placed* find(ResourceId r) const { if (!r) return nullptr; const auto* p = placed.get(r.id); return p ? p->get() : nullptr; }
    Placed* find(ViewId v) const { const ViewOf* r = v ? view_resource.get(v.id) : nullptr; return r ? r->placed : nullptr; }
    ResourceId twin(ResourceId r) const { const Placed* p = find(r); return p && p->depth ? p->depth->id : r; }   // what the renderer calls it
    bool share_depth(Placed& p, const ResourceDesc& d);
    void leave_depth(Placed& p);
    void read(Placed* p, bool now = false) { if (p && !p->gpu_owned.load(std::memory_order_relaxed)) refresh(*p, now); }
    void written(Placed* p) { if (!p) return; p->gpu_owned = true; if (p->first_level) show_from(*p, 0); }
    void read_constants(const ConstantRange& c) {
        Placed* p = find(c.buffer);
        if (!p || p->gpu_owned.load(std::memory_order_relaxed)) return;
        if (p->small) refresh_small_buffer(*p, c.first * 16, std::min(c.count, 4096u) * 16); else refresh(*p);
    }
    void stage(const PipelineState& s, Stage stage, uint32_t dirty);
    void before_draw(const PipelineState& s, uint32_t dirty, bool indexed);
    void before_dispatch(const PipelineState& s, uint32_t dirty);

    // upload.cpp
    void refresh(Placed& p, bool now = false);                  // now: a copy stays, so it may not take what was there some pictures ago
    void refresh_small_buffer(Placed& p, uint32_t from = 0, uint32_t bytes = UINT32_MAX);      // the part that is read
    void refresh_samples(Placed& p, bool all_of_it);
    bool still_blank(Placed& p, uint32_t subresource, const std::byte* memory, uint64_t bytes, bool all_of_it);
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
