// Maps, updates and copies. Staging textures are readback buffers whose rows lie as subresource_layout() says.
#include "bgfx/gpu.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

static uint32_t copy_aspect(const NativeResource& r) { return r.desc.bind & BindDepthStencil ? uint32_t(d3d::ClearFlag::Depth) : 0; }
static d3d::Box native_box(const Box& b) { return {b.left, b.top, b.front, b.right, b.bottom, b.back}; }
static size_t position(const NativeResource& staging, const SubresourceLayout& l, uint32_t x, uint32_t y, uint32_t z) {
    const FormatInfo f = format_info(staging.desc.format);
    return l.offset + size_t(z) * l.slice_pitch + size_t(y / f.block) * l.row_pitch + size_t(x / f.block) * f.bytes;
}

bool BgfxGpuImpl::ready_for_cpu(const NativeResource& r, bool no_wait) {
    if (r.epoch >= epoch_) { if (no_wait) { submit(); return false; } submit(); }
    return reached(r.epoch, !no_wait);
}

Mapped BgfxGpuImpl::map(ResourceId id, uint32_t sub, MapType type, bool no_wait) {
    NativeResource* r = resources_.get(id.id);
    if (!r || (!r->buffer && !r->texture)) return {};
    const SubresourceLayout l = subresource_layout(r->desc, sub);
    if (r->pointer) {
        const bool readback = r->staging || type == MapType::Read || type == MapType::ReadWrite;
        if (readback && !ready_for_cpu(*r, no_wait)) return {};
        if (!readback && type == MapType::WriteDiscard) { r->pointer = static_cast<std::byte*>(d3d::mapDiscard(work(), r->buffer)); uploaded_ += l.size; }
        return r->pointer ? Mapped{{r->pointer + l.offset, l.size}, l.row_pitch, l.slice_pitch} : Mapped{};
    }
    if (type == MapType::Read || type == MapType::ReadWrite) { log("the CPU reads a resource that is not staging"); return {}; }
    // Memory the CPU does not see: the caller writes a copy and unmap() records the upload. What it does not write becomes zero.
    const d3d::Transient t = d3d::allocTransient(work(), uint32_t(l.size), 256);
    if (!t.data) return {};
    uploaded_ += l.size;
    std::memset(t.data, 0, l.size);
    writes_[{id.id, sub}] = t;
    return {{static_cast<std::byte*>(t.data), l.size}, l.row_pitch, l.slice_pitch};
}
void BgfxGpuImpl::unmap(ResourceId id, uint32_t sub) {
    const auto it = writes_.find({id.id, sub});
    if (it == writes_.end()) return;
    const d3d::Transient t = it->second;
    writes_.erase(it);
    const NativeResource* r = resources_.get(id.id);
    const SubresourceLayout l = subresource_layout(r->desc, sub);
    if (r->texture) d3d::copyBufferToTexture(work(), r->texture, sub, nullptr, t.buffer, t.offset, l.row_pitch, l.slice_pitch, copy_aspect(*r));
    else d3d::copyBuffer(work(), r->buffer, 0, t.buffer, t.offset, uint32_t(l.size));
}

void BgfxGpuImpl::update(ResourceId id, uint32_t sub, const Box* box, const SubresourceData& data) {
    NativeResource* r = resources_.get(id.id);
    if (!r || data.bytes.empty()) return;
    uploaded_ += data.bytes.size();
    if (r->texture) {
        const d3d::Box b = box ? native_box(*box) : d3d::Box{};
        d3d::updateTexture(work(), r->texture, sub, box ? &b : nullptr, data.bytes.data(), data.row_pitch, data.slice_pitch);
    } else if (r->buffer && r->desc.kind == ResourceKind::Buffer) {
        const uint32_t at = box ? box->left : 0, end = std::min(box ? box->right : r->desc.width, r->desc.width);
        if (at < end) d3d::updateBuffer(work(), r->buffer, at, uint32_t(std::min<size_t>(end - at, data.bytes.size())), data.bytes.data());
        r->epoch = epoch_;
    } else {
        log("update of a staging texture");
    }
}

void BgfxGpuImpl::staging_copy(NativeResource& s, uint32_t sub, uint32_t x, uint32_t y, uint32_t z, NativeResource& t, uint32_t tsub, const Box& box, bool to_staging) {
    const SubresourceLayout l = subresource_layout(s.desc, sub);
    const uint32_t at = uint32_t(position(s, l, x, y, z));
    const d3d::Box b = native_box(box);
    if (to_staging) d3d::copyTextureToBuffer(work(), s.buffer, at, l.row_pitch, l.slice_pitch, t.texture, tsub, &b, copy_aspect(t));
    else d3d::copyBufferToTexture(work(), t.texture, tsub, &b, s.buffer, at, l.row_pitch, l.slice_pitch, copy_aspect(t));
    s.epoch = epoch_;
}

void BgfxGpuImpl::copy_resource(ResourceId d, ResourceId s) {
    NativeResource *to = resources_.get(d.id), *from = resources_.get(s.id);
    if (!to || !from) return;
    if (to->texture && from->texture) return d3d::copyResource(work(), to->texture, from->texture);
    if (to->buffer && from->buffer) {
        d3d::copyBuffer(work(), to->buffer, 0, from->buffer, 0, std::min(d3d::getSize(to->buffer), d3d::getSize(from->buffer)));
        to->epoch = from->epoch = epoch_;
        return;
    }
    NativeResource &staging = to->buffer ? *to : *from, &texture = to->buffer ? *from : *to;
    if (!staging.staging || !texture.texture) return;
    for (uint32_t i = 0; i < std::min(subresource_count(staging.desc), subresource_count(texture.desc)); ++i) {
        const SubresourceLayout l = subresource_layout(texture.desc, i);
        staging_copy(staging, i, 0, 0, 0, texture, i, {0, 0, 0, l.width, l.height, l.depth}, to->buffer != nullptr);
    }
}

void BgfxGpuImpl::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* box) {
    NativeResource *to = resources_.get(d.id), *from = resources_.get(s.id);
    if (!to || !from) return;
    if (to->texture && from->texture) {
        const d3d::Box b = box ? native_box(*box) : d3d::Box{};
        return d3d::copyTexture(work(), to->texture, ds, x, y, z, from->texture, ss, box ? &b : nullptr);
    }
    if (to->desc.kind == ResourceKind::Buffer && from->desc.kind == ResourceKind::Buffer) {
        const uint32_t at = box ? box->left : 0, end = std::min(box ? box->right : from->desc.width, from->desc.width);
        if (at < end && x < to->desc.width) d3d::copyBuffer(work(), to->buffer, x, from->buffer, at, std::min(end - at, to->desc.width - x));
        to->epoch = from->epoch = epoch_;
        return;
    }
    const SubresourceLayout l = subresource_layout(from->desc, ss);
    const Box whole = box ? *box : Box{0, 0, 0, l.width, l.height, l.depth};
    if (to->staging && from->texture) return staging_copy(*to, ds, x, y, z, *from, ss, whole, true);
    if (from->staging && to->texture) {
        const Box place{x, y, z, x + whole.right - whole.left, y + whole.bottom - whole.top, z + whole.back - whole.front};
        return staging_copy(*from, ss, whole.left, whole.top, whole.front, *to, ds, place, false);
    }
    log("copy between two staging textures");
}

void BgfxGpuImpl::copy_counter(ResourceId d, uint32_t offset, ViewId v) {
    NativeResource* r = resources_.get(d.id);
    d3d::View* p = value(views_, v);
    if (!r || !r->buffer || !p) return;
    d3d::copyCounter(work(), r->buffer, offset, p);
    r->epoch = epoch_;
}
void BgfxGpuImpl::set_counter(ViewId v, uint32_t n) { counters_[v.id] = n; }
void BgfxGpuImpl::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) {
    d3d::Texture *to = native(d), *from = native(s);
    if (to && from) d3d::resolve(work(), to, ds, from, ss, native_format(f).format);
}
void BgfxGpuImpl::generate_mips(ViewId v) { if (d3d::View* p = value(views_, v)) d3d::generateMips(work(), p); }

}  // namespace nue::d3d11x
