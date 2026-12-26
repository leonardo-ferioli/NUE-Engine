// The device: creation, lifetime, lists. The checks are in validate.cpp, the context calls in immediate.cpp and recorder.cpp.
#include "device/fragments.hpp"
#include "device/immediate.hpp"
#include "device/validate.hpp"
#include <algorithm>
#include <utility>

namespace nue::d3d11x {

struct Device::Impl {
    Impl(Gpu& g, DeviceDesc d) : gpu(g), desc(std::move(d)), caps(g.caps()), context(g, objects, counters) {}
    Gpu& gpu;
    DeviceDesc desc;
    GpuCaps caps;
    Objects objects;
    Counters counters;
    ImmediateContext context;
    FragmentMasks masks;
    uint32_t presents = 0;

    void reject(const std::string& why) { ++counters.rejected; if (desc.log) desc.log("d3d11x: " + why); }
    // Adds an object and asks the renderer for it; takes it back when the renderer refuses.
    template <class H, class T, class F> H create(Table<T>& table, T value, const char* what, F&& make) {
        H h;
        { std::unique_lock lock(objects.mutex); h.id = table.add(std::move(value)); }
        if (make(h)) return h;
        { std::unique_lock lock(objects.mutex); table.remove(h.id); }
        reject(std::string("the renderer refused a ") + what);
        return {};
    }
    template <class T> void condemn(Table<T>& table, ObjectKind::Value kind, uint32_t id) {
        std::unique_lock lock(objects.mutex);
        if (table.condemn(id)) objects.condemned.push_back({kind, id, ++objects.serial});
    }
    bool bound(ObjectKind::Value kind, uint32_t id) const;
    void collect();
};

bool Device::Impl::bound(ObjectKind::Value kind, uint32_t id) const {
    const PipelineState& s = context.state();
    const auto any = [&](const auto& handles) { return std::any_of(handles.begin(), handles.end(), [&](const auto& h) { return h.id == id; }); };
    switch (kind) {
        case ObjectKind::Resource:
            if (s.index_buffer.id == id) return true;
            for (const VertexBuffer& b : s.vertex_buffers) if (b.buffer.id == id) return true;
            for (const StageState& st : s.stages) for (const ConstantRange& c : st.constants) if (c.buffer.id == id) return true;
            return false;
        case ObjectKind::View:
            for (const StageState& st : s.stages) if (any(st.resources)) return true;
            return any(s.targets) || any(s.pixel_storage) || any(s.compute_storage) || s.depth_target.id == id;
        case ObjectKind::Sampler: return std::any_of(s.stages.begin(), s.stages.end(), [&](const StageState& st) { return any(st.samplers); });
        case ObjectKind::Shader: return std::any_of(s.stages.begin(), s.stages.end(), [&](const StageState& st) { return st.shader.id == id; });
        case ObjectKind::Blend: return s.blend.id == id;
        case ObjectKind::Depth: return s.depth.id == id;
        case ObjectKind::Raster: return s.raster.id == id;
        case ObjectKind::Layout: return s.layout.id == id;
        default: return false;
    }
}

// Lets go of the destroyed objects nothing can reach any more: not bound, no view of them left, no list or open recording that is older than their destruction.
void Device::Impl::collect() {
    std::unique_lock lock(objects.mutex);
    // Going through many of them for each picture costs more than what the few that can go now keep.
    if (objects.condemned.empty() || (objects.condemned.size() > 512 && ++presents % 8)) return;
    uint64_t oldest = UINT64_MAX;
    for (const auto& [id, serial] : objects.list_serials) oldest = std::min(oldest, serial);
    std::erase_if(objects.recordings, [](const auto& w) { return w.expired(); });
    for (const auto& w : objects.recordings) if (const auto began = w.lock()) oldest = std::min(oldest, began->load());
    std::vector<Objects::Condemned> free_now;
    std::erase_if(objects.condemned, [&](const Objects::Condemned& c) {
        if (oldest < c.serial) return false;
        if (c.kind == ObjectKind::Resource && objects.view_counts[c.id]) return false;
        if (bound(c.kind, c.id)) return false;
        free_now.push_back(c);
        if (c.kind == ObjectKind::View) if (const View* v = objects.views.get(c.id)) --objects.view_counts[v->resource.id];
        return true;
    });
    for (const Objects::Condemned& c : free_now) {
        gpu.destroy(c.kind, c.id);
        switch (c.kind) {
            case ObjectKind::Resource: objects.resources.remove(c.id); objects.view_counts.erase(c.id); break;
            case ObjectKind::View: objects.views.remove(c.id); break;
            case ObjectKind::Sampler: objects.samplers.remove(c.id); break;
            case ObjectKind::Blend: objects.blends.remove(c.id); break;
            case ObjectKind::Depth: objects.depths.remove(c.id); break;
            case ObjectKind::Raster: objects.rasters.remove(c.id); break;
            case ObjectKind::Layout: objects.layouts.remove(c.id); break;
            case ObjectKind::Shader: objects.shaders.remove(c.id); break;
            case ObjectKind::Query: objects.queries.remove(c.id); break;
            default: break;
        }
    }
}

Device::Device(Gpu& gpu, DeviceDesc desc) : impl_(std::make_unique<Impl>(gpu, std::move(desc))) {}
Device::~Device() = default;

// ---- creation
ResourceId Device::create_resource(const ResourceDesc& desc, std::span<const SubresourceData> data) {
    ResourceDesc d = desc;
    if (const std::string why = complete(d); !why.empty()) { impl_->reject(why); return {}; }
    if (!data.empty() && data.size() < subresource_count(d)) { impl_->reject("initial data for some subresources only"); return {}; }
    return impl_->create<ResourceId>(impl_->objects.resources, d, "resource", [&](ResourceId id) { return impl_->gpu.create_resource(id, d, data); });
}
ResourceId Device::create_placed(const ResourceDesc& desc, const Placement& where) {
    ResourceDesc d = desc;
    if (const std::string why = complete(d); !why.empty()) { impl_->reject(why); return {}; }
    if (where.memory.empty()) { impl_->reject("placed resource without memory"); return {}; }
    return impl_->create<ResourceId>(impl_->objects.resources, d, "placed resource", [&](ResourceId id) { return impl_->gpu.create_placed(id, d, where); });
}
ViewId Device::create_view(ResourceId r, const ViewDesc& desc) {
    if (const ResourceDesc* d = describe(r); d && wants_fragment_mask(desc, *d)) r = impl_->masks.get(*this, *d);
    ViewDesc v = desc;
    {
        std::unique_lock lock(impl_->objects.mutex);
        const ResourceDesc* d = impl_->objects.resources.get(r.id);
        std::string why = d ? complete(v, *d) : "view of a resource that does not exist";
        if (!why.empty()) { lock.unlock(); impl_->reject(why); return {}; }
        ++impl_->objects.view_counts[r.id];
    }
    const ViewId id = impl_->create<ViewId>(impl_->objects.views, View{r, v}, "view", [&](ViewId x) { return impl_->gpu.create_view(x, r, v); });
    if (!id) { std::unique_lock lock(impl_->objects.mutex); --impl_->objects.view_counts[r.id]; }
    return id;
}
ViewId Device::create_view(ResourceId r, ViewKind kind) {
    const ResourceDesc* d = describe(r);
    if (!d) { impl_->reject("view of a resource that does not exist"); return {}; }
    return create_view(r, whole_view(*d, kind));
}
SamplerId Device::create_sampler(const SamplerDesc& d) { return impl_->create<SamplerId>(impl_->objects.samplers, char{}, "sampler", [&](SamplerId id) { return impl_->gpu.create_sampler(id, d); }); }
BlendId Device::create_blend(const BlendDesc& desc) {
    BlendDesc d = desc;
    if (!d.independent) d.targets.fill(d.targets[0]);
    return impl_->create<BlendId>(impl_->objects.blends, char{}, "blend state", [&](BlendId id) { return impl_->gpu.create_blend(id, d); });
}
DepthId Device::create_depth(const DepthDesc& d) { return impl_->create<DepthId>(impl_->objects.depths, char{}, "depth state", [&](DepthId id) { return impl_->gpu.create_depth(id, d); }); }
RasterId Device::create_raster(const RasterDesc& d) { return impl_->create<RasterId>(impl_->objects.rasters, char{}, "rasterizer state", [&](RasterId id) { return impl_->gpu.create_raster(id, d); }); }

LayoutId Device::create_layout(std::span<const InputElement> elements, std::span<const std::byte> vertex_shader) {
    dxbc::Shader s;
    std::vector<Attribute> attributes;
    const dxbc::ParseResult r = dxbc::parse(vertex_shader, s);
    const std::string why = r.ok ? match_layout(elements, s.inputs, attributes) : r.error;
    if (!why.empty()) { impl_->reject("input layout: " + why); return {}; }
    return impl_->create<LayoutId>(impl_->objects.layouts, char{}, "input layout", [&](LayoutId id) { return impl_->gpu.create_layout(id, attributes); });
}
ShaderId Device::create_shader(std::span<const std::byte> dxbc) {
    TranslateOptions o;
    o.max_uniform_range = impl_->caps.max_uniform_range; o.draw_parameters = impl_->caps.draw_parameters; o.demote_discard = impl_->caps.demote_discard;
    TranslatedShader s;
    if (const TranslateResult r = translate(dxbc, o, s); !r.ok) { impl_->reject("shader: " + r.error); return {}; }
    if (s.kind == dxbc::ShaderKind::Geometry && !impl_->caps.geometry_shader) { impl_->reject("shader: this renderer has no geometry shaders"); return {}; }
    uint32_t resources = 0;
    for (const ShaderBinding& b : s.bindings) resources += b.kind == BindingKind::Texture || b.kind == BindingKind::TexelBuffer || b.kind == BindingKind::StorageRead;
    if (impl_->caps.max_stage_resources && resources > impl_->caps.max_stage_resources)
        impl_->reject("shader: reads " + std::to_string(resources) + " resources, the renderer allows " + std::to_string(impl_->caps.max_stage_resources));   // a warning: the renderer may have another way
    return impl_->create<ShaderId>(impl_->objects.shaders, s, "shader", [&](ShaderId id) { return impl_->gpu.create_shader(id, s, dxbc); });
}
QueryId Device::create_query(QueryType t) { return impl_->create<QueryId>(impl_->objects.queries, t, "query", [&](QueryId id) { return impl_->gpu.create_query(id, t); }); }

// ---- lifetime
void Device::destroy(ResourceId r) { impl_->condemn(impl_->objects.resources, ObjectKind::Resource, r.id); }
void Device::destroy(ViewId v) { impl_->condemn(impl_->objects.views, ObjectKind::View, v.id); }
void Device::destroy(SamplerId s) { impl_->condemn(impl_->objects.samplers, ObjectKind::Sampler, s.id); }
void Device::destroy(BlendId b) { impl_->condemn(impl_->objects.blends, ObjectKind::Blend, b.id); }
void Device::destroy(DepthId d) { impl_->condemn(impl_->objects.depths, ObjectKind::Depth, d.id); }
void Device::destroy(RasterId r) { impl_->condemn(impl_->objects.rasters, ObjectKind::Raster, r.id); }
void Device::destroy(LayoutId l) { impl_->condemn(impl_->objects.layouts, ObjectKind::Layout, l.id); }
void Device::destroy(ShaderId s) { impl_->condemn(impl_->objects.shaders, ObjectKind::Shader, s.id); }
void Device::destroy(QueryId q) { impl_->condemn(impl_->objects.queries, ObjectKind::Query, q.id); }
void Device::destroy(ListId l) {   // a running list holds its own reference to the stream
    std::unique_lock lock(impl_->objects.mutex);
    if (impl_->objects.lists.get(l.id)) { impl_->objects.lists.remove(l.id); impl_->objects.list_serials.erase(l.id); }
}

const ResourceDesc* Device::describe(ResourceId r) const { std::shared_lock lock(impl_->objects.mutex); return impl_->objects.resources.get(r.id); }
const ViewDesc* Device::describe(ViewId v) const { std::shared_lock lock(impl_->objects.mutex); const View* x = impl_->objects.views.get(v.id); return x ? &x->desc : nullptr; }
ResourceId Device::resource_of(ViewId v) const { std::shared_lock lock(impl_->objects.mutex); const View* x = impl_->objects.views.get(v.id); return x ? x->resource : ResourceId{}; }
const TranslatedShader* Device::describe(ShaderId s) const { std::shared_lock lock(impl_->objects.mutex); return impl_->objects.shaders.get(s.id); }

// ---- contexts and lists
Context& Device::immediate() { return impl_->context; }
const PipelineState& Device::state() const { return impl_->context.state(); }
std::unique_ptr<Recorder> Device::create_deferred(ListRules rules) {
    auto r = std::make_unique<Recorder>(*this, rules);
    std::unique_lock lock(impl_->objects.mutex);
    r->began_ = std::make_shared<std::atomic<uint64_t>>(impl_->objects.serial);
    impl_->objects.recordings.push_back(r->began_);
    return r;
}
ListId Device::finish(Recorder& deferred) {
    auto stream = std::make_shared<const CommandStream>(deferred.take());
    std::unique_lock lock(impl_->objects.mutex);
    const uint64_t began = deferred.began_ ? deferred.began_->load() : 0;
    ListId l;
    l.id = impl_->objects.lists.add({std::move(stream)});
    impl_->objects.list_serials[l.id] = began;
    if (deferred.began_) *deferred.began_ = impl_->objects.serial;
    return l;
}

// ---- synchronisation
bool Device::query_result(QueryId q, std::span<std::byte> out) { return q && impl_->gpu.query_result(q, out); }
uint64_t Device::insert_fence() { return impl_->gpu.insert_fence(); }
bool Device::fence_pending(uint64_t f) { return !impl_->gpu.fence_done(f); }
void Device::wait_fence(uint64_t f) { impl_->gpu.wait_fence(f); }
void Device::present(ResourceId image, uint32_t interval) { impl_->gpu.present(image, interval); impl_->collect(); }

DeviceStats Device::stats() const {
    DeviceStats s;
    const Counters& c = impl_->counters;
    s.draws = c.draws; s.dispatches = c.dispatches; s.lists = c.lists; s.hints = c.hints; s.rejected = c.rejected;
    std::shared_lock lock(impl_->objects.mutex);
    const Objects& o = impl_->objects;
    s.alive = {o.resources.alive(), o.views.alive(), o.samplers.alive(), o.blends.alive(), o.depths.alive(), o.rasters.alive(), o.layouts.alive(), o.shaders.alive(), o.queries.alive()};
    return s;
}

}  // namespace nue::d3d11x
