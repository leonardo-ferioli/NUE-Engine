// Context calls -> bytes.
#include "device/wire.hpp"
#include <cstring>
#include <utility>

namespace nue::d3d11x {
using namespace wire;

namespace {
template <class T> std::span<const std::byte> raw(const T& v) { return std::as_bytes(std::span<const T>(&v, 1)); }
template <class T> std::span<const std::byte> raw(std::span<const T> v) { return std::as_bytes(v); }
}  // namespace

void Recorder::put(Command c, std::span<const std::byte> a, std::span<const std::byte> b, std::span<const std::byte> d) {
    auto& out = stream_.bytes;
    const size_t payload = a.size() + b.size() + d.size(), at = out.size();
    const Header h{uint16_t(c), 0, uint32_t(payload)};
    out.resize(at + sizeof h + padded(payload));   // the padding is zero
    std::memcpy(out.data() + at, &h, sizeof h);
    size_t to = at + sizeof h;
    for (const auto& part : {a, b, d}) {
        if (!part.empty()) std::memcpy(out.data() + to, part.data(), part.size());
        to += part.size();
    }
    ++stream_.commands;
}

CommandStream Recorder::take() {
    maps_.clear();
    CommandStream s = std::exchange(stream_, {});
    s.rules = rules_;
    return s;
}

void Recorder::set_shader(Stage s, ShaderId id) { put(Command::SetShader, raw(TwoWords{uint32_t(s), id.id})); }
void Recorder::set_constant_buffers(Stage s, uint32_t first, std::span<const ConstantRange> b) { put(Command::SetConstantBuffers, raw(Bind{uint32_t(s), first, uint32_t(b.size()), 0}), raw(b)); }
void Recorder::set_shader_resources(Stage s, uint32_t first, std::span<const ViewId> v) { put(Command::SetShaderResources, raw(Bind{uint32_t(s), first, uint32_t(v.size()), 0}), raw(v)); }
void Recorder::set_samplers(Stage s, uint32_t first, std::span<const SamplerId> v) { put(Command::SetSamplers, raw(Bind{uint32_t(s), first, uint32_t(v.size()), 0}), raw(v)); }
void Recorder::set_unordered_views(Stage s, uint32_t first, std::span<const ViewId> v, std::span<const uint32_t> counters) {
    put(Command::SetUnorderedViews, raw(Bind{uint32_t(s), first, uint32_t(v.size()), uint32_t(counters.size())}), raw(v), raw(counters));
}
void Recorder::inherit(BindingClass w, Stage s, uint32_t slot, Stage from, uint32_t from_slot) { put(Command::Inherit, raw(InheritArgs{uint32_t(w), uint32_t(s), slot, uint32_t(from), from_slot})); }
void Recorder::set_input_layout(LayoutId l) { put(Command::SetInputLayout, raw(l)); }
void Recorder::set_vertex_buffers(uint32_t first, std::span<const VertexBuffer> b) { put(Command::SetVertexBuffers, raw(Bind{0, first, uint32_t(b.size()), 0}), raw(b)); }
void Recorder::set_index_buffer(ResourceId r, IndexSize s, uint32_t offset) { put(Command::SetIndexBuffer, raw(ThreeWords{r.id, uint32_t(s), offset})); }
void Recorder::set_topology(Topology t) { put(Command::SetTopology, raw(t)); }
void Recorder::set_render_targets(std::span<const ViewId> t, ViewId depth) { put(Command::SetRenderTargets, raw(Bind{0, 0, uint32_t(t.size()), depth.id}), raw(t)); }
void Recorder::set_blend(BlendId b, const std::array<float, 4>& f, uint32_t mask) { put(Command::SetBlend, raw(BlendArgs{b.id, mask, f})); }
void Recorder::set_depth(DepthId d, uint32_t ref) { put(Command::SetDepth, raw(TwoWords{d.id, ref})); }
void Recorder::set_raster(RasterId r) { put(Command::SetRaster, raw(r)); }
void Recorder::set_viewports(std::span<const Viewport> v) { put(Command::SetViewports, raw(v)); }
void Recorder::set_scissors(std::span<const Rect> v) { put(Command::SetScissors, raw(v)); }
void Recorder::clear_state() { put(Command::ClearState, {}); }

void Recorder::draw(const DrawArgs& a) { put(Command::Draw, raw(DrawWords{a.count, a.instances, a.first, a.first_instance, a.base_vertex, a.indexed})); }
void Recorder::draw_indirect(ResourceId r, uint32_t offset, bool indexed) { put(Command::DrawIndirect, raw(ThreeWords{r.id, offset, indexed})); }
void Recorder::dispatch(uint32_t x, uint32_t y, uint32_t z) { put(Command::Dispatch, raw(ThreeWords{x, y, z})); }
void Recorder::dispatch_indirect(ResourceId r, uint32_t offset) { put(Command::DispatchIndirect, raw(TwoWords{r.id, offset})); }
void Recorder::clear_color(ViewId v, const std::array<float, 4>& c) { put(Command::ClearColor, raw(v), raw(c)); }
void Recorder::clear_storage(ViewId v, const std::array<uint32_t, 4>& c, bool f) { put(Command::ClearStorage, raw(TwoWords{v.id, f}), raw(c)); }
void Recorder::clear_depth(ViewId v, uint32_t flags, float depth, uint8_t stencil) { put(Command::ClearDepth, raw(ClearDepthArgs{v.id, flags, depth, stencil})); }

Mapped Recorder::map(ResourceId r, uint32_t sub, MapType type, bool) {
    const ResourceDesc* d = resources_.describe(r);
    const auto it = maps_.find({r.id, sub});
    const bool allowed = type == MapType::WriteDiscard || (type == MapType::WriteNoOverwrite && it != maps_.end());
    if (!d || sub >= subresource_count(*d) || !allowed) { ++rejected_; return {}; }
    const SubresourceLayout l = subresource_layout(*d, sub);
    Shadow& s = maps_[{r.id, sub}];
    if (type == MapType::WriteDiscard) s.bytes.assign(l.size, std::byte{0});
    s.open = true;
    return {s.bytes, l.row_pitch, l.slice_pitch};
}
void Recorder::unmap(ResourceId r, uint32_t sub) {
    const auto it = maps_.find({r.id, sub});
    if (it == maps_.end() || !it->second.open) return;
    it->second.open = false;
    put(Command::Write, raw(TwoWords{r.id, sub}), it->second.bytes);
}

void Recorder::update(ResourceId r, uint32_t sub, const Box* box, const SubresourceData& data) {
    put(Command::Update, raw(UpdateArgs{r.id, sub, box ? 1u : 0u, box ? *box : Box{}, data.row_pitch, data.slice_pitch}), data.bytes);
}
void Recorder::copy_resource(ResourceId d, ResourceId s) { put(Command::CopyResource, raw(TwoWords{d.id, s.id})); }
void Recorder::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* box) {
    put(Command::CopyRegion, raw(CopyArgs{d.id, ds, x, y, z, s.id, ss, box ? 1u : 0u, box ? *box : Box{}}));
}
void Recorder::copy_counter(ResourceId d, uint32_t offset, ViewId v) { put(Command::CopyCounter, raw(ThreeWords{d.id, offset, v.id})); }
void Recorder::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) { put(Command::Resolve, raw(ResolveArgs{d.id, ds, s.id, ss, uint32_t(f)})); }
void Recorder::generate_mips(ViewId v) { put(Command::GenerateMips, raw(v)); }
void Recorder::begin_query(QueryId q) { put(Command::BeginQuery, raw(q)); }
void Recorder::end_query(QueryId q) { put(Command::EndQuery, raw(q)); }
void Recorder::hint(Hint h, uint64_t argument) { put(Command::Hint, raw(HintArgs{uint32_t(h), 0, argument})); }
void Recorder::write_when_done(void* where, uint64_t value, uint32_t bytes) { put(Command::WriteWhenDone, raw(WhenDoneArgs{uint64_t(reinterpret_cast<uintptr_t>(where)), value, bytes, 0})); }
void Recorder::execute(ListId l, bool restore) { put(Command::Execute, raw(TwoWords{l.id, restore})); }
void Recorder::flush() { put(Command::Flush, {}); }

}  // namespace nue::d3d11x
