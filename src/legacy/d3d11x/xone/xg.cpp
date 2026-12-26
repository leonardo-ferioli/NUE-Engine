#include "xone/xg.hpp"
#include "xone/names.hpp"

namespace nue::d3d11x::xone {

static void write(const tiling::Layout& l, uint32_t block, LayoutAbi& out) {
    out.bytes = l.size; out.alignment = l.alignment; out.levels = l.levels; out.plane_count = l.plane_count;
    for (uint32_t p = 0; p < l.plane_count; ++p) {
        const tiling::Plane& from = l.planes[p];
        LayoutPlaneAbi& to = out.planes[p];
        to = {uint32_t(from.kind), from.size, from.offset, l.alignment, from.element_bytes, {}};
        for (uint32_t i = 0; i < l.levels; ++i) {
            const tiling::Level& v = from.levels[i];
            const bool small = v.mode == tiling::Depth1D || v.mode == tiling::Display1D || v.mode == tiling::Thin1D || v.mode == tiling::LinearAligned || v.mode == tiling::LinearGeneral;
            to.levels[i] = {v.slice_bytes * v.slices, v.offset, v.slice_bytes, v.pitch * block, v.pitch * from.element_bytes, small ? 256u : l.alignment, v.pitch, v.rows, v.slices, v.width, v.height, v.slices,
                            l.samples, v.mode, 0};
        }
    }
}
template <class D> static bool compute(const TiledDescAbi<D>* d, tiling::Layout& l) {
    if (!d) return false;
    if (tiling::compute(convert(d->d), d->tile_mode, l, d->pitch)) return true;
    not_done(keep("the layout of a texture with format " + std::to_string(d->d.format) + " and tile mode " + std::to_string(d->tile_mode)));
    return false;
}

// ---- computers: the same numbers, kept, and where each texel is. Not a COM object: it begins with AddRef.
struct IComputer;
class Computer final : public abi::Object<Computer, abi::Interface<IComputer>> {
public:
    static constexpr Guid kIids[] = {abi::kIidUnknown};
    Computer(const tiling::Layout& l, uint32_t block) : layout_(l), block_(block) {
        static const uint64_t* table = [] {
            TableBuilder t("XGTextureAddressComputer", 16);
            t.set<Primary, &Computer::AddRef>(0, "AddRef").set<Primary, &Computer::Release>(1, "Release").set<Primary, &Computer::GetResourceLayout>(2, "GetResourceLayout");
            t.set<Primary, &Computer::GetTexelElementOffsetBytes>(4, "GetTexelElementOffsetBytes");
            return t.finish();
        }();
        vtable = table;
    }
    HResult GetResourceLayout(LayoutAbi* out) { if (!out) return abi::E_InvalidArg; write(layout_, block_, *out); return abi::S_Ok; }
    uint64_t GetTexelElementOffsetBytes(uint32_t plane, uint32_t level, uint64_t x, uint32_t y, uint32_t slice, uint32_t sample) {
        if (plane >= layout_.plane_count || level >= layout_.levels) return ~uint64_t(0);
        return tiling::element_offset(layout_, plane, level, uint32_t(x), y, slice, sample);
    }
private:
    tiling::Layout layout_;
    uint32_t block_;
};
template <class D> static HResult make_computer(const TiledDescAbi<D>* d, void** out) {
    if (!out) return abi::E_InvalidArg;
    tiling::Layout l;
    if (!compute(d, l)) { *out = nullptr; return abi::E_InvalidArg; }
    *out = (new Computer(l, format_info(Format(d->d.format)).block))->guest();
    return abi::S_Ok;
}
template <class D> static HResult give_layout(const TiledDescAbi<D>* d, LayoutAbi* out) {
    tiling::Layout l;
    if (!out || !compute(d, l)) return abi::E_InvalidArg;
    write(l, format_info(Format(d->d.format)).block, *out);
    return abi::S_Ok;
}

HResult XGCreateTexture1DComputer(const TiledDescAbi<Texture1DDescAbi>* d, void** out) { return make_computer(d, out); }
HResult XGCreateTexture2DComputer(const TiledDescAbi<Texture2DDescAbi>* d, void** out) { return make_computer(d, out); }
HResult XGCreateTexture3DComputer(const TiledDescAbi<Texture3DDescAbi>* d, void** out) { return make_computer(d, out); }
HResult XGComputeTexture2DLayout(const TiledDescAbi<Texture2DDescAbi>* d, LayoutAbi* out) { return give_layout(d, out); }
HResult XGComputeTexture3DLayout(const TiledDescAbi<Texture3DDescAbi>* d, LayoutAbi* out) { return give_layout(d, out); }

static ResourceDesc describe(ResourceKind kind, uint32_t format, uint32_t w, uint32_t h, uint32_t layers, uint32_t samples, uint32_t bind) {
    ResourceDesc d;
    d.kind = kind; d.format = Format(format); d.width = w; d.height = h ? h : 1; d.samples = samples ? samples : 1; d.bind = bind & 0xff;
    (kind == ResourceKind::Texture3D ? d.depth : d.layers) = layers ? layers : 1;
    return d;
}
uint32_t XGComputeOptimalTileMode(uint32_t dimension, uint32_t format, uint32_t w, uint32_t h, uint32_t layers, uint32_t samples, uint32_t bind, uint32_t) {
    return tiling::best_mode(describe(dimension >= 2 && dimension <= 4 ? ResourceKind(dimension) : ResourceKind::Texture2D, format, w, h, layers, samples, bind));
}
HResult XGComputeOptimalDepthStencilTileModes(uint32_t format, uint32_t w, uint32_t h, uint32_t layers, uint32_t samples, uint32_t, uint32_t* depth, uint32_t* stencil) {
    const uint32_t mode = tiling::best_depth_mode(describe(ResourceKind::Texture2D, format, w, h, layers, samples, BindDepthStencil));
    if (depth) *depth = mode;
    if (stencil) *stencil = mode;
    return abi::S_Ok;
}

}  // namespace nue::d3d11x::xone
