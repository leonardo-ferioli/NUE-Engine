// The immediate context: keeps the state and hands resolved work to the renderer.
#pragma once
#include "device/objects.hpp"
#include <array>
#include <atomic>
#include <memory>

namespace nue::d3d11x {

struct Counters { std::atomic<uint64_t> draws{0}, dispatches{0}, lists{0}, hints{0}, rejected{0}; };

class ImmediateContext final : public Context {
public:
    ImmediateContext(Gpu& gpu, Objects& objects, Counters& counters) : gpu_(gpu), objects_(objects), counters_(counters) {}
    const PipelineState& state() const { return s_; }

    void set_shader(Stage, ShaderId) override;
    void set_constant_buffers(Stage, uint32_t, std::span<const ConstantRange>) override;
    void set_shader_resources(Stage, uint32_t, std::span<const ViewId>) override;
    void set_samplers(Stage, uint32_t, std::span<const SamplerId>) override;
    void set_unordered_views(Stage, uint32_t, std::span<const ViewId>, std::span<const uint32_t>) override;
    void inherit(BindingClass, Stage, uint32_t, Stage, uint32_t) override;
    void set_input_layout(LayoutId) override;
    void set_vertex_buffers(uint32_t, std::span<const VertexBuffer>) override;
    void set_index_buffer(ResourceId, IndexSize, uint32_t) override;
    void set_topology(Topology) override;
    void set_render_targets(std::span<const ViewId>, ViewId) override;
    void set_blend(BlendId, const std::array<float, 4>&, uint32_t) override;
    void set_depth(DepthId, uint32_t) override;
    void set_raster(RasterId) override;
    void set_viewports(std::span<const Viewport>) override;
    void set_scissors(std::span<const Rect>) override;
    void clear_state() override;
    void draw(const DrawArgs&) override;
    void draw_indirect(ResourceId, uint32_t, bool) override;
    void dispatch(uint32_t, uint32_t, uint32_t) override;
    void dispatch_indirect(ResourceId, uint32_t) override;
    void clear_color(ViewId, const std::array<float, 4>&) override;
    void clear_storage(ViewId, const std::array<uint32_t, 4>&, bool) override;
    void clear_depth(ViewId, uint32_t, float, uint8_t) override;
    Mapped map(ResourceId, uint32_t, MapType, bool) override;
    void unmap(ResourceId, uint32_t) override;
    void update(ResourceId, uint32_t, const Box*, const SubresourceData&) override;
    void copy_resource(ResourceId, ResourceId) override;
    void copy_region(ResourceId, uint32_t, uint32_t, uint32_t, uint32_t, ResourceId, uint32_t, const Box*) override;
    void copy_counter(ResourceId, uint32_t, ViewId) override;
    void resolve(ResourceId, uint32_t, ResourceId, uint32_t, Format) override;
    void generate_mips(ViewId) override;
    void begin_query(QueryId) override;
    void end_query(QueryId) override;
    void hint(Hint, uint64_t) override;
    void write_when_done(void*, uint64_t, uint32_t) override;
    void execute(ListId, bool) override;
    void flush() override;

private:
    template <class A, class B> void bind(A& slots, uint32_t first, std::span<const B> values, uint32_t dirty);
    bool is_view(ViewId v, ViewKind k);
    bool ready_to_draw();
    void reject() { ++counters_.rejected; }
    // Before the parts of the state in these bits (Dirty) change: the list that runs keeps what they were, to give its caller's state back.
    void change(uint32_t bits) {
        dirty_ |= bits;
        if (depth_ && (bits & ~saved_[depth_ - 1]->has)) save(bits & ~saved_[depth_ - 1]->has);
    }
    void save(uint32_t bits);
    const StageState& caller_stage(Stage s) const;     // what inherit() reads: the stage as it was when the list that runs began

    Gpu& gpu_;
    Objects& objects_;
    Counters& counters_;
    PipelineState s_;
    static constexpr uint32_t kNesting = 8;
    struct Saved { uint32_t has = 0; PipelineState state; };
    std::array<std::unique_ptr<Saved>, kNesting> saved_;   // of each list that runs. A state is kilobytes and most lists hold one draw: only what they change is copied
    uint32_t dirty_ = DirtyAll;
    uint32_t depth_ = 0;             // of nested lists
    bool fixed_targets_ = false;     // the list that runs draws to the targets of its caller
};

}  // namespace nue::d3d11x
