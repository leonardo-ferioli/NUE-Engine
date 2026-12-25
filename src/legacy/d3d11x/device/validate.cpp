#include "device/validate.hpp"
#include <algorithm>
#include <bit>
#include <cctype>

namespace nue::d3d11x {

std::string complete(ResourceDesc& d) {
    if (!d.width) return "resource without a size";
    if (d.kind == ResourceKind::Buffer) {
        d.height = d.depth = d.layers = d.mips = d.samples = 1;
        if ((d.misc & MiscStructured) && (!d.stride || d.stride % 4 || d.stride > 2048)) return "bad stride of a structured buffer";
        if ((d.bind & BindConstantBuffer) && d.width % 16) return "constant buffer size is not a multiple of 16";
        return {};
    }
    d.height = std::max(1u, d.height); d.depth = std::max(1u, d.depth); d.layers = std::max(1u, d.layers); d.samples = std::max(1u, d.samples);
    if (d.kind != ResourceKind::Texture3D) d.depth = 1; else d.layers = 1;
    if (d.kind == ResourceKind::Texture1D) d.height = 1;
    if (d.width > 16384 || d.height > 16384 || d.depth > 2048 || d.layers > 2048) return "texture too large";
    if (!format_info(d.format).bytes) return "unknown format " + std::to_string(uint32_t(d.format));
    if ((d.misc & MiscTextureCube) && (d.layers % 6 || d.width != d.height)) return "cube texture that is not a cube";
    const uint32_t chain = uint32_t(std::bit_width(std::max({d.width, d.height, d.depth})));
    if (!d.mips) d.mips = chain;
    if (d.mips > chain) return "more mips than the size allows";
    if (d.samples > 1 && d.mips != 1) return "multisampled texture with mips";
    return {};
}

ViewDesc whole_view(const ResourceDesc& r, ViewKind kind) {
    ViewDesc v;
    v.kind = kind;
    const bool array = r.layers > 1, ms = r.samples > 1;
    switch (r.kind) {
        case ResourceKind::Buffer: v.dim = ViewDim::Buffer; break;
        case ResourceKind::Texture1D: v.dim = array ? ViewDim::Texture1DArray : ViewDim::Texture1D; break;
        case ResourceKind::Texture3D: v.dim = ViewDim::Texture3D; break;
        case ResourceKind::Texture2D:
            if ((r.misc & MiscTextureCube) && kind == ViewKind::ShaderResource) v.dim = r.layers > 6 ? ViewDim::CubeArray : ViewDim::Cube;
            else v.dim = ms ? (array ? ViewDim::Texture2DMSArray : ViewDim::Texture2DMS) : array ? ViewDim::Texture2DArray : ViewDim::Texture2D;
            break;
    }
    return v;
}

std::string complete(ViewDesc& v, const ResourceDesc& r) {
    static constexpr uint32_t needs[] = {BindShaderResource, BindUnorderedAccess, BindRenderTarget, BindDepthStencil};
    if (!(r.bind & needs[size_t(v.kind)])) return "the resource was not made for this kind of view";
    const bool buffer = r.kind == ResourceKind::Buffer;
    if (buffer != (v.dim == ViewDim::Buffer)) return "view dimension does not fit the resource";
    if (buffer) {
        const uint32_t size = v.flags & ViewRaw ? 4 : v.format != Format::Unknown ? format_info(v.format).bytes : r.stride;
        if (!size) return "buffer view without an element size";
        const uint32_t total = r.width / size;
        if (v.first_element >= total) return "buffer view past the end";
        if (v.elements == kAll) v.elements = total - v.first_element;
        if (!v.elements || v.elements > total - v.first_element) return "buffer view past the end";
        v.first_mip = v.first_layer = 0; v.mips = v.layers = 1;
        return {};
    }
    if (v.format == Format::Unknown) v.format = r.format;
    const FormatInfo a = format_info(v.format), b = format_info(r.format);
    if (!a.bytes || a.bytes != b.bytes) return "view format does not fit the resource";
    if (a.typeless) return "view of a typeless format";
    if (v.first_mip >= r.mips) return "view of a mip that does not exist";
    if (v.kind != ViewKind::ShaderResource) v.mips = 1;
    v.mips = std::min(v.mips, r.mips - v.first_mip);
    const bool array = v.dim == ViewDim::Texture1DArray || v.dim == ViewDim::Texture2DArray || v.dim == ViewDim::Texture2DMSArray || v.dim == ViewDim::CubeArray;
    const bool slices = v.dim == ViewDim::Texture3D && v.kind != ViewKind::ShaderResource;   // render to, or store in, a range of depth slices
    const uint32_t total = slices ? std::max(1u, r.depth >> v.first_mip) : r.layers;
    if (v.dim == ViewDim::Cube) { v.first_layer = 0; v.layers = 6; }
    else if (!array && !slices) { v.first_layer = 0; v.layers = 1; }
    if (v.first_layer >= total) return "view of a layer that does not exist";
    v.layers = std::min(v.layers, total - v.first_layer);
    if (!v.layers || !v.mips) return "empty view";
    if ((v.dim == ViewDim::Cube || v.dim == ViewDim::CubeArray) && (v.layers % 6 || r.width != r.height)) return "cube view of something that is not a cube";
    v.first_element = 0; v.elements = 0;
    return {};
}

static bool same_text(const std::string& a, const std::string& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

std::string match_layout(std::span<const InputElement> elements, const std::vector<dxbc::SignatureElement>& inputs, std::vector<Attribute>& out) {
    out.clear();
    std::array<uint32_t, kVertexBuffers> end{};
    std::vector<uint32_t> offsets;
    for (const InputElement& e : elements) {
        if (e.slot >= kVertexBuffers) return "vertex buffer slot out of range";
        const uint32_t size = format_info(e.format).bytes;
        if (!size) return "unknown format of vertex element " + e.semantic;
        const uint32_t align = std::min(size, 4u), offset = e.offset == kAll ? (end[e.slot] + align - 1) / align * align : e.offset;
        offsets.push_back(offset);
        end[e.slot] = offset + size;
    }
    for (const dxbc::SignatureElement& in : inputs) {
        if (in.system_value) continue;   // vertex and instance numbers
        const auto it = std::find_if(elements.begin(), elements.end(), [&](const InputElement& e) { return e.semantic_index == in.semantic_index && same_text(e.semantic, in.semantic); });
        if (it == elements.end()) {
            if (!in.used_mask) continue;
            return "the vertex shader reads " + in.semantic + std::to_string(in.semantic_index) + ", which the layout does not have";
        }
        out.push_back({in.reg, it->format, it->slot, offsets[size_t(it - elements.begin())], it->per_instance, it->step});
    }
    return {};
}

}  // namespace nue::d3d11x
