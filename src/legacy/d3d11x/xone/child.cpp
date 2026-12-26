#include "xone/child.hpp"
#include "xone/device.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"
#include <algorithm>
#include <cstdio>

namespace nue::d3d11x::xone {

// ---- names, identifiers (d3d11.h) and tables of each kind
struct KindInfo { const char* name; Guid iid, base; };
static constexpr Guid kChild{0x1841e5c8, 0x16b0, 0x489b, {0xbc, 0xc8, 0x44, 0xcf, 0xb0, 0xd5, 0xde, 0xae}}, kResource{0xdc8e63f3, 0xd12b, 0x4952, {0xb4, 0x7b, 0x5e, 0x45, 0x02, 0x6a, 0x86, 0x2d}},
    kView{0x839d1216, 0xbb2e, 0x412b, {0xb7, 0xf4, 0xa9, 0xdb, 0xeb, 0xe0, 0x8e, 0xd1}}, kAsync{0x4b35d0cd, 0x1e15, 0x4258, {0x9c, 0x98, 0x1b, 0x13, 0x33, 0xf6, 0xdd, 0x3b}};
static constexpr KindInfo kKinds[size_t(Kind::Count)] = {
    {"ID3D11Buffer", {0x48570b85, 0xd1ee, 0x4fcd, {0xa2, 0x50, 0xeb, 0x35, 0x07, 0x22, 0xb0, 0x37}}, kResource},
    {"ID3D11Texture1D", {0xf8fb5c27, 0xc6b3, 0x4f75, {0xa4, 0xc8, 0x43, 0x9a, 0xf2, 0xef, 0x56, 0x4c}}, kResource},
    {"ID3D11Texture2D", {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}}, kResource},
    {"ID3D11Texture3D", {0x037e866e, 0xf56d, 0x4357, {0xa8, 0xaf, 0x9d, 0xab, 0xbe, 0x6e, 0x25, 0x0e}}, kResource},
    {"ID3D11ShaderResourceView", {0xb0e06fe0, 0x8192, 0x4e1a, {0xb1, 0xca, 0x36, 0xd7, 0x41, 0x47, 0x10, 0xb2}}, kView},
    {"ID3D11UnorderedAccessView", {0x28acf509, 0x7f5c, 0x48f6, {0x86, 0x11, 0xf3, 0x16, 0x01, 0x0a, 0x63, 0x80}}, kView},
    {"ID3D11RenderTargetView", {0xdfdba067, 0x0b8d, 0x4865, {0x87, 0x5b, 0xd7, 0xb4, 0x51, 0x6c, 0xc1, 0x64}}, kView},
    {"ID3D11DepthStencilView", {0x9fdac92a, 0x1876, 0x48c3, {0xaf, 0xad, 0x25, 0xb9, 0x4f, 0x84, 0xa9, 0xb6}}, kView},
    {"ID3D11SamplerState", {0xda6fea51, 0x564c, 0x4487, {0x98, 0x10, 0xf0, 0xd0, 0xf9, 0xb4, 0xe3, 0xa5}}, kChild},
    {"ID3D11BlendState", {0x75b68faa, 0x347d, 0x4159, {0x8f, 0x45, 0xa0, 0x64, 0x0f, 0x01, 0xcd, 0x9a}}, kChild},
    {"ID3D11DepthStencilState", {0x03823efb, 0x8d8f, 0x4e1c, {0x9a, 0xa2, 0xf6, 0x4b, 0xb2, 0xcb, 0xfd, 0xf1}}, kChild},
    {"ID3D11RasterizerState", {0x9bb4ab81, 0xab1a, 0x4d8f, {0xb5, 0x06, 0xfc, 0x04, 0x20, 0x0b, 0x6e, 0xe7}}, kChild},
    {"ID3D11InputLayout", {0xe4819ddc, 0x4cf0, 0x4025, {0xbd, 0x26, 0x5d, 0xe8, 0x2a, 0x3e, 0x07, 0xb7}}, kChild},
    {"ID3D11VertexShader", {0x3b301d64, 0xd678, 0x4289, {0x88, 0x97, 0x22, 0xf8, 0x92, 0x8b, 0x72, 0xf3}}, kChild},
    {"ID3D11HullShader", {0x8e5c6061, 0x628a, 0x4c8e, {0x82, 0x64, 0xbb, 0xe4, 0x5c, 0xb3, 0xd5, 0xdd}}, kChild},
    {"ID3D11DomainShader", {0xf582c508, 0x0f36, 0x490c, {0x99, 0x77, 0x31, 0xee, 0xce, 0x26, 0x8c, 0xfa}}, kChild},
    {"ID3D11GeometryShader", {0x38325b96, 0xeffb, 0x4022, {0xba, 0x02, 0x2e, 0x79, 0x5b, 0x70, 0x27, 0x5c}}, kChild},
    {"ID3D11PixelShader", {0xea82e40d, 0x51dc, 0x4f33, {0x93, 0xd4, 0xdb, 0x7c, 0x91, 0x25, 0xae, 0x8c}}, kChild},
    {"ID3D11ComputeShader", {0x4f5b196e, 0xc2bd, 0x495e, {0xbd, 0x01, 0x1f, 0xde, 0xd3, 0x8e, 0x49, 0x69}}, kChild},
    {"ID3D11Query", {0xd6c00747, 0x87b7, 0x425e, {0xb8, 0x4d, 0x44, 0xd1, 0x08, 0x56, 0x0a, 0xfd}}, kAsync},
    {"ID3D11CommandList", {0xa24bc4d1, 0x769e, 0x43f7, {0x80, 0x13, 0x98, 0xff, 0x56, 0x6c, 0x18, 0xe2}}, kChild},
};
static_assert(kKinds[size_t(Kind::CommandList)].name);

static const uint64_t* make_table(Kind kind) {
    using I = abi::Interface<IChild>;
    TableBuilder t(kKinds[size_t(kind)].name, 24);
    t.set<I, &Child::QueryInterface>(0, "QueryInterface").set<I, &Child::AddRef>(1, "AddRef").set<I, &Child::Release>(2, "Release").set<I, &Child::GetDevice>(3, "GetDevice")
     .set<I, &Child::GetPrivateData>(4, "GetPrivateData").set<I, &Child::SetPrivateData>(5, "SetPrivateData").set<I, &Child::SetPrivateDataInterface>(6, "SetPrivateDataInterface");
    // Slot 7 is a method that the PC does not have: everything after it is one further.
    switch (kind) {
        case Kind::Buffer: case Kind::Texture1D: case Kind::Texture2D: case Kind::Texture3D:
            t.set<I, &Resource::GetType>(8, "GetType").set<I, &Resource::SetEvictionPriority>(9, "SetEvictionPriority").set<I, &Resource::GetEvictionPriority>(10, "GetEvictionPriority")
             .set<I, &Resource::GetDesc>(12, "GetDesc");
            break;
        case Kind::ShaderResourceView: case Kind::UnorderedAccessView: case Kind::RenderTargetView: case Kind::DepthStencilView:
            t.set<I, &View::GetResource>(8, "GetResource").set<I, &View::GetDesc>(9, "GetDesc");
            break;
        case Kind::Sampler: t.set<I, &Sampler::GetDesc>(8, "GetDesc").set<I, &Sampler::GetRaw>(9, "GetDescriptor"); break;
        case Kind::Blend: t.set<I, &BlendState::GetDesc>(8, "GetDesc"); break;
        case Kind::Depth: t.set<I, &DepthState::GetDesc>(8, "GetDesc"); break;
        case Kind::Raster: t.set<I, &RasterState::GetDesc>(8, "GetDesc"); break;
        case Kind::Query: t.set<I, &Query::GetDataSize>(8, "GetDataSize").set<I, &Query::GetDesc>(9, "GetDesc"); break;
        case Kind::CommandList: t.set<I, &CommandList::GetContextFlags>(8, "GetContextFlags"); break;
        default: break;
    }
    return t.finish();
}
static const uint64_t* table_of(Kind kind) {
    static const std::array<const uint64_t*, size_t(Kind::Count)> tables = [] {
        std::array<const uint64_t*, size_t(Kind::Count)> t{};
        for (size_t i = 0; i < t.size(); ++i) t[i] = make_table(Kind(i));
        return t;
    }();
    return tables[size_t(kind)];
}

// ---- Child
Child::Child(Kind kind, uint32_t id) : id_(id), kind_(kind) { vtable = table_of(kind); }

HResult Child::QueryInterface(const Guid* iid, void** out) {
    if (!out) return abi::E_Pointer;
    const KindInfo& k = kKinds[size_t(kind_)];
    if (*iid == abi::kIidUnknown || *iid == k.iid || *iid == k.base || *iid == kChild) { *out = guest(); AddRef(); return abi::S_Ok; }
    *out = nullptr;
    unknown_interface(k.name, *iid);
    return abi::E_NoInterface;
}
uint32_t Child::Release() {
    const uint64_t before = counts_.fetch_sub(1, std::memory_order_acq_rel);
    drop(before, 1);
    return uint32_t(before - 1);
}
void Child::unpin() { drop(counts_.fetch_sub(kPin, std::memory_order_acq_rel), kPin); }

// The last one of either kind: the handle goes back to the device, which keeps it while a list or the renderer needs it.
void Child::drop(uint64_t before, uint64_t taken) {
    if (before != taken) return;
    Session* s = session();
    const auto end = [&](auto* object) { if (s && object->id()) s->device.destroy(object->handle()); delete object; };
    switch (kind_) {
        case Kind::Buffer: case Kind::Texture1D: case Kind::Texture2D: case Kind::Texture3D: return end(static_cast<Resource*>(this));
        case Kind::ShaderResourceView: case Kind::UnorderedAccessView: case Kind::RenderTargetView: case Kind::DepthStencilView: return end(static_cast<View*>(this));
        case Kind::Sampler: return end(static_cast<Sampler*>(this));
        case Kind::Blend: return end(static_cast<BlendState*>(this));
        case Kind::Depth: return end(static_cast<DepthState*>(this));
        case Kind::Raster: return end(static_cast<RasterState*>(this));
        case Kind::InputLayout: return end(static_cast<InputLayout*>(this));
        case Kind::Query: return end(static_cast<Query*>(this));
        case Kind::CommandList: return end(static_cast<CommandList*>(this));
        default: return end(static_cast<Shader*>(this));
    }
}
void Child::GetDevice(void** out) { *out = live().device_object->share(); }
HResult Child::GetPrivateData(const Guid*, uint32_t* size, void*) { if (size) *size = 0; return HResult(0x887A0002); }   // DXGI_ERROR_NOT_FOUND
HResult Child::SetPrivateData(const Guid*, uint32_t, const void*) { return abi::S_Ok; }                                  // names for debuggers
HResult Child::SetPrivateDataInterface(const Guid*, void*) { return abi::S_Ok; }

// ---- the kinds
void Resource::GetType(uint32_t* out) { *out = uint32_t(kind() == Kind::Buffer ? ResourceKind::Buffer : kind() == Kind::Texture1D ? ResourceKind::Texture1D : kind() == Kind::Texture2D ? ResourceKind::Texture2D : ResourceKind::Texture3D); }
void Resource::GetDesc(void* out) { std::memcpy(out, abi_, size_); }
void View::GetResource(void** out) { resource_->AddRef(); *out = resource_->guest(); }
void View::GetDesc(void* out) { std::memcpy(out, &desc_, view_desc_size(kind())); }
uint32_t Query::GetDataSize() {
    switch (QueryType(desc_.type)) {
        case QueryType::Event: case QueryType::OcclusionPredicate: return 4;
        case QueryType::TimestampDisjoint: return 16;
        case QueryType::PipelineStatistics: return 88;
        default: return 8;
    }
}

void unknown_interface(const char* of, const Guid& g) {
    char text[160];
    std::snprintf(text, sizeof text, "%s has no interface %08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", of, g.a, g.b, g.c, g.d[0], g.d[1], g.d[2], g.d[3], g.d[4], g.d[5], g.d[6], g.d[7]);
    say(text);
}

}  // namespace nue::d3d11x::xone
