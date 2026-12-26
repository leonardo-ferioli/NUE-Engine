// The renderer of the tests: draws nothing, keeps resources in ordinary memory (maps, updates and copies work) and hashes every call with what it depends on.
// Two runs that make the same calls give the same hash, on every platform.
// Any thread can call it, as titles that load while they draw need. The order in which threads arrive is part of the hash.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

namespace nue::d3d11x {

class NullGpu : public Gpu {
public:
    explicit NullGpu(GpuCaps caps = {});
    ~NullGpu() override;
    uint64_t hash() const;
    uint64_t calls() const;
    std::span<const std::byte> memory(ResourceId r) const;             // laid out as subresource_layout() says
    void set_fences_done(bool automatic);                              // false: fences stay pending until finish_fences()
    void finish_fences();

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
