// Resources in memory that the game chose, for a renderer that only knows its own: every such resource gets a twin in the renderer, and its content follows the
// memory. Sits between the device and any other Gpu:   PlacedGpu placed(gpu); Device device(placed);
//
//   constant buffers   compared with what was uploaded last each time a draw uses them
//   textures, buffers  uploaded (tiles undone) at the first use, and looked at again after memory_changed(): a few samples decide
//   targets, depth and whatever the GPU has written live in the renderer only; nothing is copied back to the game's memory
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include <functional>

namespace nue::d3d11x {

// Calls `use` while the game cannot take these bytes back, and returns true; false, without a call, when some of them are not there now. Titles that stream give the
// large levels of a texture back and go on drawing with the small ones.
using HoldMemory = std::function<bool(const void* memory, uint64_t bytes, const std::function<void()>& use)>;

struct PlacedStats { uint64_t constant_uploads = 0, uploads = 0, uploaded_bytes = 0, checks = 0, absent = 0; };

class PlacedGpu final : public Gpu {
public:
    explicit PlacedGpu(Gpu& inner, std::function<void(const std::string&)> log = {});
    ~PlacedGpu() override;
    void set_hold_memory(HoldMemory hold);          // before the first draw. Without it all of a resource's memory is there for as long as the resource
    // Any thread: the game says that memory changed (cache flushes, copies made by the CPU): all of it, some of it, or what the GPU reads through its first cache only,
    // which large buffers written for the next draws are and textures are not.
    void memory_changed();
    void memory_changed(const void* where, uint64_t bytes);
    void buffers_changed();
    // Work thread: a fill of memory. True when it is a plane of a placed depth texture: that one was cleared instead, and the memory needs no fill.
    bool fill_depth(const void* memory, uint64_t bytes, uint32_t value);
    PlacedStats stats() const;

    GpuCaps caps() const override;
    bool create_resource(ResourceId, const ResourceDesc&, std::span<const SubresourceData>) override;
    bool create_placed(ResourceId, const ResourceDesc&, const Placement&) override;
    bool create_view(ViewId, ResourceId, const ViewDesc&) override;
    bool create_sampler(SamplerId, const SamplerDesc&) override;
    bool create_blend(BlendId, const BlendDesc&) override;
    bool create_depth(DepthId, const DepthDesc&) override;
    bool create_raster(RasterId, const RasterDesc&) override;
    bool create_layout(LayoutId, std::span<const Attribute>) override;
    bool create_shader(ShaderId, const TranslatedShader&, std::span<const std::byte>) override;
    bool create_query(QueryId, QueryType) override;
    void destroy(ObjectKind::Value, uint32_t) override;
    void draw(const PipelineState&, uint32_t, const DrawArgs&) override;
    void draw_indirect(const PipelineState&, uint32_t, ResourceId, uint32_t, bool) override;
    void dispatch(const PipelineState&, uint32_t, uint32_t, uint32_t, uint32_t) override;
    void dispatch_indirect(const PipelineState&, uint32_t, ResourceId, uint32_t) override;
    void clear_color(ViewId, const std::array<float, 4>&) override;
    void clear_storage(ViewId, const std::array<uint32_t, 4>&, bool) override;
    void clear_depth(ViewId, uint32_t, float, uint8_t) override;
    Mapped map(ResourceId, uint32_t, MapType, bool) override;
    void unmap(ResourceId, uint32_t) override;
    void update(ResourceId, uint32_t, const Box*, const SubresourceData&) override;
    void copy_resource(ResourceId, ResourceId) override;
    void copy_region(ResourceId, uint32_t, uint32_t, uint32_t, uint32_t, ResourceId, uint32_t, const Box*) override;
    void copy_counter(ResourceId, uint32_t, ViewId) override;
    void set_counter(ViewId, uint32_t) override;
    void resolve(ResourceId, uint32_t, ResourceId, uint32_t, Format) override;
    void generate_mips(ViewId) override;
    void begin_query(QueryId) override;
    void end_query(QueryId) override;
    bool query_result(QueryId, std::span<std::byte>) override;
    uint64_t insert_fence() override;
    bool fence_done(uint64_t) override;
    void wait_fence(uint64_t) override;
    void write_when_done(void*, uint64_t, uint32_t) override;
    void flush() override;
    void present(ResourceId, uint32_t) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::d3d11x
