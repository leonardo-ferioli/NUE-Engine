// Level A, the device: creates objects, owns the immediate context and the command lists. See docs/LEGACY_D3D11X.md.
// Threads: create, destroy and the deferred contexts can be used from any thread (one thread per deferred context); the immediate context belongs to one thread.
#pragma once
#include "nue_legacy/d3d11x/command_stream.hpp"
#include <functional>
#include <memory>

namespace nue::d3d11x {

struct DeviceDesc { std::function<void(const std::string&)> log; };   // called for every rejected creation

struct DeviceStats { uint64_t draws = 0, dispatches = 0, lists = 0, hints = 0, rejected = 0; std::array<uint32_t, ObjectKind::Count> alive{}; };

class Device final : public ResourceLookup {
public:
    explicit Device(Gpu& gpu, DeviceDesc desc = {});
    ~Device() override;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    // Every create function returns an empty handle when the description is not valid or the renderer refuses it.
    ResourceId create_resource(const ResourceDesc& d, std::span<const SubresourceData> data = {});
    ResourceId create_placed(const ResourceDesc& d, const Placement& where);
    ViewId create_view(ResourceId r, const ViewDesc& d);
    ViewId create_view(ResourceId r, ViewKind kind);                   // the view a null description gives: the whole resource
    SamplerId create_sampler(const SamplerDesc& d);
    BlendId create_blend(const BlendDesc& d);
    DepthId create_depth(const DepthDesc& d);
    RasterId create_raster(const RasterDesc& d);
    LayoutId create_layout(std::span<const InputElement> elements, std::span<const std::byte> vertex_shader);   // only the input signature of the shader is used
    ShaderId create_shader(std::span<const std::byte> dxbc);
    QueryId create_query(QueryType type);

    // An object that is still bound, or that a list still names, lives on until neither is true (checked in present()).
    void destroy(ResourceId r); void destroy(ViewId v); void destroy(SamplerId s); void destroy(BlendId b); void destroy(DepthId d); void destroy(RasterId r);
    void destroy(LayoutId l); void destroy(ShaderId s); void destroy(QueryId q);
    void destroy(ListId l);

    const ResourceDesc* describe(ResourceId r) const override;
    const ViewDesc* describe(ViewId v) const;                          // resolved: real ranges and format
    ResourceId resource_of(ViewId v) const;                            // of a view of a fragment mask: the texture that stands for the mask
    const TranslatedShader* describe(ShaderId s) const;

    Context& immediate();
    const PipelineState& state() const;                                // the Get functions of the immediate context
    std::unique_ptr<Recorder> create_deferred(ListRules rules = {});
    ListId finish(Recorder& deferred);                                 // FinishCommandList: the recorder starts again with default state

    bool query_result(QueryId q, std::span<std::byte> out);
    uint64_t insert_fence();
    bool fence_pending(uint64_t fence);
    void wait_fence(uint64_t fence);
    void present(ResourceId image, uint32_t interval);

    DeviceStats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::d3d11x
