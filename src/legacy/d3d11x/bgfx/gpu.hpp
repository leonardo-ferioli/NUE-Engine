// The adapter over NUE's bgfx. Creation can come from any thread; everything that records (work.cpp, transfer.cpp, sync.cpp) from the thread of the immediate context.
#pragma once
#include "bgfx/completion.hpp"
#include "bgfx/convert.hpp"
#include "nue_legacy/d3d11x/bgfx_gpu.hpp"
#include <atomic>
#include <deque>
#include <map>
#include <mutex>

namespace nue::d3d11x {

template <class T> class Slots {   // id -> object. Reading takes no lock: chunks never move.
public:
    ~Slots() { for (auto& c : chunks_) delete[] c.load(); }
    T* get(uint32_t id) const {
        T* c = id / kChunk < kChunks ? chunks_[id / kChunk].load(std::memory_order_acquire) : nullptr;
        return c ? c + id % kChunk : nullptr;
    }
    T* put(uint32_t id, T value) {
        if (id / kChunk >= kChunks) return nullptr;
        std::lock_guard lock(mutex_);
        auto& c = chunks_[id / kChunk];
        if (!c.load()) c.store(new T[kChunk](), std::memory_order_release);
        T* t = c.load() + id % kChunk;
        *t = std::move(value);
        return t;
    }
    template <class F> void each(F&& f) { for (auto& c : chunks_) if (T* t = c.load()) for (uint32_t i = 0; i < kChunk; ++i) f(t[i]); }
private:
    static constexpr uint32_t kChunk = 256, kChunks = 4096;
    std::array<std::atomic<T*>, kChunks> chunks_{};
    std::mutex mutex_;
};

struct NativeResource {
    ResourceDesc desc;
    d3d::Buffer* buffer = nullptr;      // buffers, and staging textures: rows as subresource_layout() says
    d3d::Texture* texture = nullptr;
    std::byte* pointer = nullptr;       // memory the CPU sees
    bool staging = false;
    uint64_t epoch = 0;                 // staging: the last submission that touches it
};
struct NativeShader {
    d3d::Shader* shader = nullptr;
    std::vector<uint8_t> constants, resources, samplers, storage;   // slots it reads, ascending
};
struct NativeQuery { QueryType type = QueryType::Event; d3d::Query* query = nullptr; uint64_t epoch = 0; };

class BgfxGpuImpl final : public BgfxGpu {
public:
    explicit BgfxGpuImpl(BgfxGpuDesc desc);
    ~BgfxGpuImpl() override;
    d3d::Texture* native(ResourceId r) const override { const NativeResource* n = resources_.get(r.id); return n ? n->texture : nullptr; }

    // create.cpp
    GpuCaps caps() const override;
    bool create_resource(ResourceId, const ResourceDesc&, std::span<const SubresourceData>) override;
    bool create_view(ViewId, ResourceId, const ViewDesc&) override;
    bool create_sampler(SamplerId, const SamplerDesc&) override;
    bool create_blend(BlendId, const BlendDesc&) override;
    bool create_depth(DepthId, const DepthDesc&) override;
    bool create_raster(RasterId, const RasterDesc&) override;
    bool create_layout(LayoutId, std::span<const Attribute>) override;
    bool create_shader(ShaderId, const TranslatedShader&, std::span<const std::byte>) override;
    bool create_query(QueryId, QueryType) override;
    void destroy(ObjectKind::Value, uint32_t) override;

    // work.cpp
    void draw(const PipelineState&, uint32_t, const DrawArgs&) override;
    void draw_indirect(const PipelineState&, uint32_t, ResourceId, uint32_t, bool) override;
    void dispatch(const PipelineState&, uint32_t, uint32_t, uint32_t, uint32_t) override;
    void dispatch_indirect(const PipelineState&, uint32_t, ResourceId, uint32_t) override;
    void clear_color(ViewId, const std::array<float, 4>&) override;
    void clear_storage(ViewId, const std::array<uint32_t, 4>&, bool) override;
    void clear_depth(ViewId, uint32_t, float, uint8_t) override;

    // transfer.cpp
    Mapped map(ResourceId, uint32_t, MapType, bool) override;
    void unmap(ResourceId, uint32_t) override;
    void update(ResourceId, uint32_t, const Box*, const SubresourceData&) override;
    void copy_resource(ResourceId, ResourceId) override;
    void copy_region(ResourceId, uint32_t, uint32_t, uint32_t, uint32_t, ResourceId, uint32_t, const Box*) override;
    void copy_counter(ResourceId, uint32_t, ViewId) override;
    void set_counter(ViewId, uint32_t) override;
    void resolve(ResourceId, uint32_t, ResourceId, uint32_t, Format) override;
    void generate_mips(ViewId) override;

    // sync.cpp
    void begin_query(QueryId) override;
    void end_query(QueryId) override;
    bool query_result(QueryId, std::span<std::byte>) override;
    uint64_t insert_fence() override;
    bool fence_done(uint64_t) override;
    void wait_fence(uint64_t) override;
    void write_when_done(uint64_t*, uint64_t) override;
    void flush() override;
    void present(ResourceId, uint32_t) override;

private:
    struct ConstantSlot { d3d::Buffer* buffer = nullptr; uint32_t offset = 0, size = 0; bool operator==(const ConstantSlot&) const = default; };
    struct StageShadow {                // what the list has now
        d3d::Shader* shader = nullptr;
        std::array<ConstantSlot, kConstantBuffers> constants{};
        std::array<d3d::View*, kResources> resources{};
        std::array<d3d::Sampler*, kSamplers> samplers{};
    };
    template <class T, class Id> static T value(const Slots<T>& t, Id id) { const T* p = id ? t.get(id.id) : nullptr; return p ? *p : T{}; }
    d3d::Buffer* buffer(ResourceId r) const { const NativeResource* n = r ? resources_.get(r.id) : nullptr; return n ? n->buffer : nullptr; }
    void log(const std::string& s) const { if (desc_.log) desc_.log("d3d11x/bgfx: " + s); }

    void push_stage(const PipelineState&, Stage);
    void push_storage(const std::array<ViewId, kStorageViews>&, bool compute);
    void push_graphics(const PipelineState&, uint32_t dirty);
    void push_compute(const PipelineState&, uint32_t dirty);
    uint32_t refresh(const PipelineState&, uint32_t dirty);   // after a destroy everything is pushed again: an address may come back as another object
    void forget_state();

    uint64_t submit();                  // the epoch that was submitted
    bool reached(uint64_t epoch, bool wait);
    bool ready_for_cpu(const NativeResource&, bool no_wait);
    void staging_copy(NativeResource& staging, uint32_t sub, uint32_t x, uint32_t y, uint32_t z, NativeResource& texture, uint32_t tsub, const Box& box, bool to_staging);

    BgfxGpuDesc desc_;
    d3d::Caps caps_;
    d3d::CommandList* list_ = nullptr;
    Slots<NativeResource> resources_;
    Slots<d3d::View*> views_;
    Slots<d3d::Sampler*> samplers_;
    Slots<d3d::BlendState*> blends_;
    Slots<d3d::DepthState*> depths_;
    Slots<d3d::RasterState*> rasters_;
    Slots<d3d::InputLayout*> layouts_;
    Slots<NativeShader> shaders_;
    Slots<NativeQuery> queries_;

    std::array<StageShadow, kStages> shadow_{};
    bool state_known_ = true;           // false: push everything
    uint32_t vertex_buffers_ = 0;       // slots the list has something in
    std::map<std::pair<uint32_t, uint32_t>, d3d::Transient> writes_;   // open maps of memory the CPU does not see
    std::map<uint32_t, uint32_t> counters_;                            // view -> value to set with the next binding

    std::mutex sync_mutex_;
    uint64_t epoch_ = 1, done_ = 0;     // epoch_: the one being recorded
    std::deque<std::pair<uint64_t, d3d::Serial>> submitted_;
    std::deque<uint64_t> frames_;
    Completion completion_;
};

}  // namespace nue::d3d11x
