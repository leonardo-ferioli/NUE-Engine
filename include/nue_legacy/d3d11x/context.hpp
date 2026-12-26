// Level A, contexts: the calls of a Direct3D 11.X device context as plain functions. The immediate context executes them, a deferred context records them
// (command_stream.hpp) and a trace writer does both.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

namespace nue::d3d11x {

enum class BindingClass : uint32_t { ConstantBuffer, ShaderResource };
// Calls about caches and synchronisation the console leaves to the game. The renderer tracks this itself: they are accepted, counted and ignored.
enum class Hint : uint32_t { FlushCaches, FlushCacheRange, WaitUntilIdle, WriteEvent, AutomaticFlush, Suspend, Resume, Unknown };

class Context {
public:
    virtual ~Context() = default;

    // ---- shaders and their bindings
    virtual void set_shader(Stage stage, ShaderId shader) = 0;
    virtual void set_constant_buffers(Stage stage, uint32_t first, std::span<const ConstantRange> buffers) = 0;
    virtual void set_shader_resources(Stage stage, uint32_t first, std::span<const ViewId> views) = 0;
    virtual void set_samplers(Stage stage, uint32_t first, std::span<const SamplerId> samplers) = 0;
    // Stage::Pixel (OMSetRenderTargetsAndUnorderedAccessViews) or Stage::Compute. counters: empty, or one a view; kAll keeps the counter.
    virtual void set_unordered_views(Stage stage, uint32_t first, std::span<const ViewId> views, std::span<const uint32_t> counters) = 0;
    // Recorded contexts: this slot takes what the immediate context has in another slot when the list is executed.
    virtual void inherit(BindingClass what, Stage stage, uint32_t slot, Stage from_stage, uint32_t from_slot) = 0;

    // ---- input
    virtual void set_input_layout(LayoutId layout) = 0;
    virtual void set_vertex_buffers(uint32_t first, std::span<const VertexBuffer> buffers) = 0;
    virtual void set_index_buffer(ResourceId buffer, IndexSize size, uint32_t offset) = 0;
    virtual void set_topology(Topology t) = 0;

    // ---- output and fixed state
    virtual void set_render_targets(std::span<const ViewId> targets, ViewId depth) = 0;
    virtual void set_blend(BlendId blend, const std::array<float, 4>& factor, uint32_t sample_mask) = 0;
    virtual void set_depth(DepthId depth, uint32_t stencil_ref) = 0;
    virtual void set_raster(RasterId raster) = 0;
    virtual void set_viewports(std::span<const Viewport> viewports) = 0;
    virtual void set_scissors(std::span<const Rect> rects) = 0;
    virtual void clear_state() = 0;

    // ---- work
    virtual void draw(const DrawArgs& args) = 0;
    virtual void draw_indirect(ResourceId args, uint32_t offset, bool indexed) = 0;
    virtual void dispatch(uint32_t x, uint32_t y, uint32_t z) = 0;
    virtual void dispatch_indirect(ResourceId args, uint32_t offset) = 0;
    virtual void clear_color(ViewId view, const std::array<float, 4>& value) = 0;
    virtual void clear_storage(ViewId view, const std::array<uint32_t, 4>& bits, bool is_float) = 0;
    virtual void clear_depth(ViewId view, uint32_t flags, float depth, uint8_t stencil) = 0;

    // ---- resources. A recorded context can only map with WriteDiscard, and with WriteNoOverwrite after that.
    virtual Mapped map(ResourceId r, uint32_t subresource, MapType type, bool no_wait = false) = 0;
    virtual void unmap(ResourceId r, uint32_t subresource) = 0;
    virtual void update(ResourceId r, uint32_t subresource, const Box* box, const SubresourceData& data) = 0;
    virtual void copy_resource(ResourceId dst, ResourceId src) = 0;
    virtual void copy_region(ResourceId dst, uint32_t dst_sub, uint32_t x, uint32_t y, uint32_t z, ResourceId src, uint32_t src_sub, const Box* box) = 0;
    virtual void copy_counter(ResourceId dst, uint32_t offset, ViewId src) = 0;
    virtual void resolve(ResourceId dst, uint32_t dst_sub, ResourceId src, uint32_t src_sub, Format f) = 0;
    virtual void generate_mips(ViewId view) = 0;

    // ---- queries, synchronisation, lists
    virtual void begin_query(QueryId q) = 0;
    virtual void end_query(QueryId q) = 0;
    virtual void hint(Hint h, uint64_t argument) = 0;
    virtual void write_when_done(void* where, uint64_t value, uint32_t bytes = 8) = 0;
    virtual void execute(ListId list, bool restore_state) = 0;
    virtual void flush() = 0;
};

}  // namespace nue::d3d11x
