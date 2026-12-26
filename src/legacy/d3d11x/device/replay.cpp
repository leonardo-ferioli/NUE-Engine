// Bytes -> context calls. Every size is checked: a stream can come from a file.
#include "device/wire.hpp"
#include <cstring>

namespace nue::d3d11x {
using namespace wire;

namespace {

// A few values copied out of the stream (it may be aligned to nothing); on the stack when they fit, as nearly always.
template <class T> class Many {
public:
    Many(const std::byte* from, size_t n) : size_(n) {
        if (n * sizeof(T) > sizeof small_) large_.resize(n);
        if (n) std::memcpy(static_cast<void*>(large_.empty() ? reinterpret_cast<T*>(small_) : large_.data()), from, n * sizeof(T));
    }
    operator std::span<const T>() const { return {large_.empty() ? reinterpret_cast<const T*>(small_) : large_.data(), size_}; }
private:
    static_assert(std::is_trivially_copyable_v<T>);
    alignas(T) std::byte small_[512];
    std::vector<T> large_;
    size_t size_ = 0;
};
struct Payload {
    std::span<const std::byte> b;
    bool ok = true;
    template <class T> T take() {
        T v{};
        if (b.size() < sizeof(T)) { ok = false; return v; }
        std::memcpy(static_cast<void*>(&v), b.data(), sizeof(T));
        b = b.subspan(sizeof(T));
        return v;
    }
    template <class T> Many<T> many(size_t n) {
        if (n > 4096 || b.size() < n * sizeof(T)) { ok = false; return Many<T>(nullptr, 0); }
        const std::byte* from = b.data();
        b = b.subspan(n * sizeof(T));
        return Many<T>(from, n);
    }
};
bool valid(uint32_t stage) { return stage < kStages; }

bool bindings(Command c, Payload& p, Context& to) {
    const auto a = p.take<Bind>();
    if (!p.ok || !valid(a.stage)) return false;
    const Stage stage = Stage(a.stage);
    switch (c) {
        case Command::SetConstantBuffers: { const auto v = p.many<ConstantRange>(a.count); if (p.ok) to.set_constant_buffers(stage, a.first, v); break; }
        case Command::SetShaderResources: { const auto v = p.many<ViewId>(a.count); if (p.ok) to.set_shader_resources(stage, a.first, v); break; }
        case Command::SetSamplers: { const auto v = p.many<SamplerId>(a.count); if (p.ok) to.set_samplers(stage, a.first, v); break; }
        case Command::SetVertexBuffers: { const auto v = p.many<VertexBuffer>(a.count); if (p.ok) to.set_vertex_buffers(a.first, v); break; }
        case Command::SetRenderTargets: { const auto v = p.many<ViewId>(a.count); if (p.ok) to.set_render_targets(v, {a.extra}); break; }
        case Command::SetUnorderedViews: { const auto v = p.many<ViewId>(a.count); const auto n = p.many<uint32_t>(a.extra); if (p.ok) to.set_unordered_views(stage, a.first, v, n); break; }
        default: return false;
    }
    return p.ok;
}

bool write(Payload& p, Context& to) {
    const auto a = p.take<TwoWords>();
    if (!p.ok) return false;
    const Mapped m = to.map({a.a}, a.b, MapType::WriteDiscard);
    if (m.bytes.empty()) return true;   // refused by the target
    const bool fits = m.bytes.size() >= p.b.size();
    if (fits && !p.b.empty()) std::memcpy(m.bytes.data(), p.b.data(), p.b.size());
    to.unmap({a.a}, a.b);
    return fits;
}

bool run(Command c, Payload p, Context& to) {
    switch (c) {
        case Command::SetConstantBuffers: case Command::SetShaderResources: case Command::SetSamplers: case Command::SetVertexBuffers: case Command::SetRenderTargets:
        case Command::SetUnorderedViews: return bindings(c, p, to);
        case Command::SetShader: { const auto a = p.take<TwoWords>(); if (!p.ok || !valid(a.a)) return false; to.set_shader(Stage(a.a), {a.b}); return true; }
        case Command::Inherit: {
            const auto a = p.take<InheritArgs>();
            if (!p.ok || !valid(a.stage) || !valid(a.from_stage) || a.what > 1) return false;
            to.inherit(BindingClass(a.what), Stage(a.stage), a.slot, Stage(a.from_stage), a.from_slot); return true;
        }
        case Command::SetInputLayout: { const auto a = p.take<LayoutId>(); if (p.ok) to.set_input_layout(a); return p.ok; }
        case Command::SetIndexBuffer: { const auto a = p.take<ThreeWords>(); if (p.ok) to.set_index_buffer({a.a}, IndexSize(a.b), a.c); return p.ok; }
        case Command::SetTopology: { const auto a = p.take<Topology>(); if (p.ok) to.set_topology(a); return p.ok; }
        case Command::SetBlend: { const auto a = p.take<BlendArgs>(); if (p.ok) to.set_blend({a.blend}, a.factor, a.mask); return p.ok; }
        case Command::SetDepth: { const auto a = p.take<TwoWords>(); if (p.ok) to.set_depth({a.a}, a.b); return p.ok; }
        case Command::SetRaster: { const auto a = p.take<RasterId>(); if (p.ok) to.set_raster(a); return p.ok; }
        case Command::SetViewports: { const auto v = p.many<Viewport>(p.b.size() / sizeof(Viewport)); if (p.ok) to.set_viewports(v); return p.ok; }
        case Command::SetScissors: { const auto v = p.many<Rect>(p.b.size() / sizeof(Rect)); if (p.ok) to.set_scissors(v); return p.ok; }
        case Command::ClearState: to.clear_state(); return true;
        case Command::Draw: { const auto a = p.take<DrawWords>(); if (p.ok) to.draw({a.count, a.instances, a.first, a.first_instance, a.base_vertex, a.indexed != 0}); return p.ok; }
        case Command::DrawIndirect: { const auto a = p.take<ThreeWords>(); if (p.ok) to.draw_indirect({a.a}, a.b, a.c != 0); return p.ok; }
        case Command::Dispatch: { const auto a = p.take<ThreeWords>(); if (p.ok) to.dispatch(a.a, a.b, a.c); return p.ok; }
        case Command::DispatchIndirect: { const auto a = p.take<TwoWords>(); if (p.ok) to.dispatch_indirect({a.a}, a.b); return p.ok; }
        case Command::ClearColor: { const auto v = p.take<ViewId>(); const auto x = p.take<std::array<float, 4>>(); if (p.ok) to.clear_color(v, x); return p.ok; }
        case Command::ClearStorage: { const auto a = p.take<TwoWords>(); const auto x = p.take<std::array<uint32_t, 4>>(); if (p.ok) to.clear_storage({a.a}, x, a.b != 0); return p.ok; }
        case Command::ClearDepth: { const auto a = p.take<ClearDepthArgs>(); if (p.ok) to.clear_depth({a.view}, a.flags, a.depth, uint8_t(a.stencil)); return p.ok; }
        case Command::Write: return write(p, to);
        case Command::Update: { const auto a = p.take<UpdateArgs>(); if (p.ok) to.update({a.resource}, a.subresource, a.has_box ? &a.box : nullptr, {p.b, a.row_pitch, a.slice_pitch}); return p.ok; }
        case Command::CopyResource: { const auto a = p.take<TwoWords>(); if (p.ok) to.copy_resource({a.a}, {a.b}); return p.ok; }
        case Command::CopyRegion: { const auto a = p.take<CopyArgs>(); if (p.ok) to.copy_region({a.dst}, a.dst_sub, a.x, a.y, a.z, {a.src}, a.src_sub, a.has_box ? &a.box : nullptr); return p.ok; }
        case Command::CopyCounter: { const auto a = p.take<ThreeWords>(); if (p.ok) to.copy_counter({a.a}, a.b, {a.c}); return p.ok; }
        case Command::Resolve: { const auto a = p.take<ResolveArgs>(); if (p.ok) to.resolve({a.dst}, a.dst_sub, {a.src}, a.src_sub, Format(a.format)); return p.ok; }
        case Command::GenerateMips: { const auto a = p.take<ViewId>(); if (p.ok) to.generate_mips(a); return p.ok; }
        case Command::BeginQuery: { const auto a = p.take<QueryId>(); if (p.ok) to.begin_query(a); return p.ok; }
        case Command::EndQuery: { const auto a = p.take<QueryId>(); if (p.ok) to.end_query(a); return p.ok; }
        case Command::Hint: { const auto a = p.take<HintArgs>(); if (!p.ok || a.hint > uint32_t(Hint::Unknown)) return false; to.hint(Hint(a.hint), a.argument); return true; }
        case Command::WriteWhenDone: { const auto a = p.take<WhenDoneArgs>(); if (p.ok) to.write_when_done(reinterpret_cast<void*>(uintptr_t(a.where)), a.value, a.bytes); return p.ok; }
        case Command::Execute: { const auto a = p.take<TwoWords>(); if (p.ok) to.execute({a.a}, a.b != 0); return p.ok; }
        case Command::Flush: to.flush(); return true;
    }
    return false;
}

}  // namespace

bool replay(std::span<const std::byte> s, Context& to) {
    while (!s.empty()) {
        Header h;
        if (s.size() < sizeof h) return false;
        std::memcpy(&h, s.data(), sizeof h);
        s = s.subspan(sizeof h);
        if (h.zero || s.size() < padded(h.bytes)) return false;
        if (!run(Command(h.command), {s.first(h.bytes)}, to)) return false;
        s = s.subspan(padded(h.bytes));
    }
    return true;
}

}  // namespace nue::d3d11x
