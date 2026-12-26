#include "device/fragments.hpp"
#include "nue_legacy/d3d11x/device.hpp"
#include <cstring>

namespace nue::d3d11x {

// What the GPU keeps when nothing is shared: 1, 2 or 4 bits for each sample, the first one lowest.
struct Identity { Format format; uint32_t word; };
static Identity identity(uint32_t samples) {
    switch (samples) {
        case 2: return {Format::R8_UINT, 0x02020202};
        case 4: return {Format::R8_UINT, 0xe4e4e4e4};
        case 8: return {Format::R32_UINT, 0x76543210};
        default: return {Format::Unknown, 0};
    }
}

bool wants_fragment_mask(const ViewDesc& v, const ResourceDesc& r) {
    return v.kind == ViewKind::ShaderResource && v.dim == ViewDim::Texture2D && v.format != Format::Unknown && v.format == identity(r.samples).format && !v.first_mip &&
           r.kind == ResourceKind::Texture2D && r.layers == 1 && (r.bind & BindShaderResource) && !(r.bind & BindDepthStencil);
}

ResourceId FragmentMasks::get(Device& device, const ResourceDesc& r) {
    std::lock_guard lock(mutex_);
    ResourceId& mask = masks_[{r.width, r.height, r.samples}];
    if (mask) return mask;
    const Identity id = identity(r.samples);
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = r.width; d.height = r.height; d.format = id.format; d.bind = BindShaderResource;
    const uint32_t row = r.width * format_info(id.format).bytes;
    std::vector<uint32_t> words((size_t(row) * r.height + 3) / 4, id.word);
    const SubresourceData data{std::as_bytes(std::span(words)).first(size_t(row) * r.height), row, 0};
    return mask = device.create_resource(d, {&data, 1});
}

}  // namespace nue::d3d11x
