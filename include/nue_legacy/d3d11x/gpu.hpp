// Level B: what the layer needs from a renderer. An adapter implements this and nothing else: `null_gpu.hpp` for tests, NUE's own bgfx for output. Objects are
// numbered by the layer: the id a create call receives is the one every later call uses, so an adapter can keep plain tables.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/d3d11x/types.hpp"
#include <memory>

namespace nue::d3d11x {

struct GpuCaps {
    uint32_t max_uniform_range = 65536;
    bool draw_parameters = false, demote_discard = false, geometry_shader = false;
    uint32_t max_stage_resources = 0;     // textures and buffers one shader can read; 0 = not limited
};

struct StageState {
    ShaderId shader;
    std::array<ConstantRange, kConstantBuffers> constants{};
    std::array<ViewId, kResources> resources{};
    std::array<SamplerId, kSamplers> samplers{};
};
// Everything a draw or a dispatch depends on.
struct PipelineState {
    std::array<StageState, kStages> stages{};
    std::array<ViewId, kStorageViews> pixel_storage{}, compute_storage{};
    LayoutId layout;
    std::array<VertexBuffer, kVertexBuffers> vertex_buffers{};
    ResourceId index_buffer; IndexSize index_size = IndexSize::Bits16; uint32_t index_offset = 0;
    Topology topology = Topology::Undefined;
    std::array<ViewId, kTargets> targets{}; ViewId depth_target;
    BlendId blend; std::array<float, 4> blend_factor{1, 1, 1, 1}; uint32_t sample_mask = 0xffffffff;
    DepthId depth; uint32_t stencil_ref = 0;
    RasterId raster;
    std::array<Viewport, kViewports> viewports{}; uint32_t viewport_count = 0;
    std::array<Rect, kViewports> scissors{}; uint32_t scissor_count = 0;

    StageState& stage(Stage s) { return stages[size_t(s)]; }
    const StageState& stage(Stage s) const { return stages[size_t(s)]; }
};
// Which parts changed since the last draw (bits). Stages: DirtyStage << stage.
// Each bit is reported until the kind of work it matters to has seen it: the compute stage and DirtyComputeStorage by dispatches, all the others by draws. Work also
// gets bits of the other kind; it ignores them.
enum Dirty : uint32_t { DirtyTargets = 1, DirtyVertexInput = 2, DirtyFixed = 4, DirtyViewports = 8, DirtyPixelStorage = 16, DirtyComputeStorage = 32, DirtyStage = 256, DirtyAll = 0xffffffff };

struct ObjectKind { enum Value : uint32_t { Resource, View, Sampler, Blend, Depth, Raster, Layout, Shader, Query, Count }; };

class Gpu {
public:
    virtual ~Gpu() = default;
    virtual GpuCaps caps() const = 0;

    virtual bool create_resource(ResourceId id, const ResourceDesc& d, std::span<const SubresourceData> data) = 0;
    // The memory belongs to the caller, who may write it at any time while the resource exists. PlacedGpu does this for a renderer that cannot.
    virtual bool create_placed(ResourceId, const ResourceDesc&, const Placement&) { return false; }
    virtual bool create_view(ViewId id, ResourceId resource, const ViewDesc& d) = 0;          // ranges are resolved: no kAll, no Unknown format
    virtual bool create_sampler(SamplerId id, const SamplerDesc& d) = 0;
    virtual bool create_blend(BlendId id, const BlendDesc& d) = 0;
    virtual bool create_depth(DepthId id, const DepthDesc& d) = 0;
    virtual bool create_raster(RasterId id, const RasterDesc& d) = 0;
    virtual bool create_layout(LayoutId id, std::span<const Attribute> attributes) = 0;
    virtual bool create_shader(ShaderId id, const TranslatedShader& s, std::span<const std::byte> dxbc) = 0;   // dxbc: what it was made from, for a renderer that takes it as it is
    virtual bool create_query(QueryId id, QueryType type) = 0;
    virtual void destroy(ObjectKind::Value kind, uint32_t id) = 0;

    virtual void draw(const PipelineState& s, uint32_t dirty, const DrawArgs& args) = 0;
    virtual void draw_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset, bool indexed) = 0;
    virtual void dispatch(const PipelineState& s, uint32_t dirty, uint32_t x, uint32_t y, uint32_t z) = 0;
    virtual void dispatch_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset) = 0;

    virtual void clear_color(ViewId view, const std::array<float, 4>& value) = 0;
    virtual void clear_storage(ViewId view, const std::array<uint32_t, 4>& bits, bool is_float) = 0;
    virtual void clear_depth(ViewId view, uint32_t flags, float depth, uint8_t stencil) = 0;

    virtual Mapped map(ResourceId r, uint32_t subresource, MapType type, bool no_wait) = 0;
    virtual void unmap(ResourceId r, uint32_t subresource) = 0;
    virtual void update(ResourceId r, uint32_t subresource, const Box* box, const SubresourceData& data) = 0;
    virtual void copy_resource(ResourceId dst, ResourceId src) = 0;
    virtual void copy_region(ResourceId dst, uint32_t dst_sub, uint32_t x, uint32_t y, uint32_t z, ResourceId src, uint32_t src_sub, const Box* box) = 0;
    virtual void copy_counter(ResourceId dst, uint32_t offset, ViewId src) = 0;
    virtual void set_counter(ViewId view, uint32_t value) = 0;
    virtual void resolve(ResourceId dst, uint32_t dst_sub, ResourceId src, uint32_t src_sub, Format f) = 0;
    virtual void generate_mips(ViewId view) = 0;

    virtual void begin_query(QueryId q) = 0;
    virtual void end_query(QueryId q) = 0;
    virtual bool query_result(QueryId q, std::span<std::byte> out) = 0;      // false: not ready

    virtual uint64_t insert_fence() = 0;                                     // grows by at least one each time
    virtual bool fence_done(uint64_t fence) = 0;
    virtual void wait_fence(uint64_t fence) = 0;                             // the CPU waits
    // Writes the low `bytes` (4 or 8) of `value` to `where` once everything before it has finished on the GPU.
    virtual void write_when_done(void* where, uint64_t value, uint32_t bytes) = 0;
    virtual void flush() = 0;
    virtual void present(ResourceId image, uint32_t interval) = 0;           // also the end of the frame
};

}  // namespace nue::d3d11x
