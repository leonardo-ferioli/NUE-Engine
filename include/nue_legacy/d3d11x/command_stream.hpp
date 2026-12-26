// Recorded context calls as bytes. One encoding serves deferred contexts, command lists and call traces: record with Recorder, run with replay().
// Layout: repeated { u16 command, u16 zero, u32 payload bytes } + payload, everything little endian and padded to 8 bytes. The command numbers are part of the
// trace format: append new ones, never renumber; change kStreamVersion when a payload changes.
#pragma once
#include "nue_legacy/d3d11x/context.hpp"
#include <atomic>
#include <map>
#include <memory>

namespace nue::d3d11x {

inline constexpr uint32_t kStreamVersion = 2;

enum class Command : uint16_t {
    SetShader = 1, SetConstantBuffers = 2, SetShaderResources = 3, SetSamplers = 4, SetUnorderedViews = 5, Inherit = 6, SetInputLayout = 7, SetVertexBuffers = 8,
    SetIndexBuffer = 9, SetTopology = 10, SetRenderTargets = 11, SetBlend = 12, SetDepth = 13, SetRaster = 14, SetViewports = 15, SetScissors = 16, ClearState = 17, Draw = 18,
    DrawIndirect = 19, Dispatch = 20, DispatchIndirect = 21, ClearColor = 22, ClearStorage = 23, ClearDepth = 24, Write = 25 /* a finished map */, Update = 26, CopyResource = 27,
    CopyRegion = 28, CopyCounter = 29, Resolve = 30, GenerateMips = 31, BeginQuery = 32, EndQuery = 33, Hint = 34, WriteWhenDone = 35, Execute = 36, Flush = 37,
};

// How a list meets the context that runs it. As in Direct3D 11: it starts from default state and sets its own targets.
struct ListRules {
    bool continues = false;     // it goes on from the caller's state, and the caller has that state again afterwards (consoles: the commands follow the caller's)
    bool own_targets = true;    // false: the targets it sets only stand for the caller's
};
struct CommandStream { std::vector<std::byte> bytes; uint32_t commands = 0; ListRules rules{}; };

// Gives the recorder the size of what is mapped.
class ResourceLookup { public: virtual ~ResourceLookup() = default; virtual const ResourceDesc* describe(ResourceId r) const = 0; };

class Recorder final : public Context {
public:
    explicit Recorder(const ResourceLookup& resources, ListRules rules = {}) : resources_(resources), rules_(rules) {}
    CommandStream take();                                    // the stream so far; the recorder starts again empty
    uint32_t rejected() const { return rejected_; }          // maps a recorded context cannot do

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
    friend class Device;
    struct Shadow { std::vector<std::byte> bytes; bool open = false; };
    void put(Command c, std::span<const std::byte> a, std::span<const std::byte> b = {}, std::span<const std::byte> d = {});
    const ResourceLookup& resources_;
    ListRules rules_;
    CommandStream stream_;
    std::map<std::pair<uint32_t, uint32_t>, Shadow> maps_;   // what WriteNoOverwrite after WriteDiscard goes on writing
    uint32_t rejected_ = 0;
    std::shared_ptr<std::atomic<uint64_t>> began_;           // when the device saw this recording begin: what keeps destroyed objects alive
};

// Runs a stream. False: the bytes are damaged or from another version; everything before the damage has been run.
bool replay(std::span<const std::byte> stream, Context& to);

}  // namespace nue::d3d11x
