// Plain types of the Direct3D 11.X layer: handles, enumerations and descriptions. The numbers of Format, BindFlags, Comparison and the rest are the public ones of
// DXGI and Direct3D 11, so a facade can pass them through. No Windows header, no guest pointer.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::d3d11x {

template <class Tag> struct Handle {
    uint32_t id = 0;   // 0: none
    explicit operator bool() const { return id != 0; }
    bool operator==(const Handle&) const = default;
};
using ResourceId = Handle<struct ResourceTag>;
using ViewId = Handle<struct ViewTag>;
using SamplerId = Handle<struct SamplerTag>;
using BlendId = Handle<struct BlendTag>;
using DepthId = Handle<struct DepthTag>;
using RasterId = Handle<struct RasterTag>;
using LayoutId = Handle<struct LayoutTag>;
using ShaderId = Handle<struct ShaderTag>;
using QueryId = Handle<struct QueryTag>;
using ListId = Handle<struct ListTag>;

enum class Stage : uint32_t { Vertex, Hull, Domain, Geometry, Pixel, Compute };
inline constexpr uint32_t kStages = 6, kConstantBuffers = 14, kResources = 128, kSamplers = 16, kStorageViews = 8, kTargets = 8, kVertexBuffers = 32, kViewports = 16;

// DXGI_FORMAT. Only the values the code names; any other number is legal.
enum class Format : uint32_t {
    Unknown = 0, R32G32B32A32_FLOAT = 2, R32G32B32_FLOAT = 6, R16G16B16A16_FLOAT = 10, R16G16B16A16_UNORM = 11, R32G32_FLOAT = 16, R32G8X24_TYPELESS = 19, D32_FLOAT_S8X24_UINT = 20,
    R10G10B10A2_UNORM = 24, R11G11B10_FLOAT = 26, R8G8B8A8_TYPELESS = 27, R8G8B8A8_UNORM = 28, R8G8B8A8_UNORM_SRGB = 29, R8G8B8A8_UINT = 30, R16G16_FLOAT = 34, R32_TYPELESS = 39,
    D32_FLOAT = 40, R32_FLOAT = 41, R32_UINT = 42, R24G8_TYPELESS = 44, D24_UNORM_S8_UINT = 45, R16_TYPELESS = 53, R16_FLOAT = 54, D16_UNORM = 55, R16_UNORM = 56, R16_UINT = 57,
    R8_UNORM = 61, R8_UINT = 62, BC1_TYPELESS = 70, BC1_UNORM = 71, BC7_UNORM_SRGB = 99, B8G8R8A8_UNORM = 87,
};

struct FormatInfo {
    uint32_t bytes = 0;            // of one pixel, or of one block
    uint32_t block = 1;            // 4: block compressed
    bool depth = false, stencil = false, typeless = false;
};
FormatInfo format_info(Format f);  // bytes == 0: not a format this layer knows

enum class ResourceKind : uint32_t { Buffer = 1, Texture1D = 2, Texture2D = 3, Texture3D = 4 };
enum class Usage : uint32_t { Default = 0, Immutable = 1, Dynamic = 2, Staging = 3 };
enum BindFlags : uint32_t {
    BindVertexBuffer = 1, BindIndexBuffer = 2, BindConstantBuffer = 4, BindShaderResource = 8, BindStreamOutput = 0x10, BindRenderTarget = 0x20, BindDepthStencil = 0x40,
    BindUnorderedAccess = 0x80,
};
enum MiscFlags : uint32_t { MiscGenerateMips = 1, MiscTextureCube = 4, MiscDrawIndirect = 0x10, MiscRawViews = 0x20, MiscStructured = 0x40 };

struct ResourceDesc {
    ResourceKind kind = ResourceKind::Buffer;
    uint32_t width = 0;            // bytes for a buffer
    uint32_t height = 1, depth = 1, layers = 1;
    uint32_t mips = 1;             // 0: the full chain
    uint32_t samples = 1;
    Format format = Format::Unknown;
    Usage usage = Usage::Default;
    uint32_t bind = 0, cpu_access = 0, misc = 0;
    uint32_t stride = 0;           // structured buffer
};
uint32_t mip_count(const ResourceDesc& d);               // with 0 resolved
uint32_t subresource_count(const ResourceDesc& d);
struct SubresourceLayout { size_t offset = 0; uint32_t row_pitch = 0, slice_pitch = 0, rows = 0, width = 0, height = 0, depth = 0; size_t size = 0; };
SubresourceLayout subresource_layout(const ResourceDesc& d, uint32_t subresource);   // tightly packed, subresources one after the other (all mips of layer 0, then layer 1 ...)

// Memory of the caller that a resource lives in, laid out as tiling::compute(description, tile_mode, layout, pitch) says; buffers have no layout.
struct Placement { std::span<std::byte> memory; uint32_t tile_mode = 0, pitch = 0; };

struct SubresourceData { std::span<const std::byte> bytes; uint32_t row_pitch = 0, slice_pitch = 0; };
struct Box { uint32_t left = 0, top = 0, front = 0, right = 0, bottom = 0, back = 0; };

enum class ViewKind : uint32_t { ShaderResource, UnorderedAccess, RenderTarget, DepthStencil };
enum class ViewDim : uint32_t { Buffer, Texture1D, Texture1DArray, Texture2D, Texture2DArray, Texture2DMS, Texture2DMSArray, Texture3D, Cube, CubeArray };
enum ViewFlags : uint32_t { ViewRaw = 1, ViewAppend = 2, ViewCounter = 4, ViewReadOnlyDepth = 8, ViewReadOnlyStencil = 16 };
inline constexpr uint32_t kAll = 0xffffffff;
struct ViewDesc {
    ViewKind kind = ViewKind::ShaderResource;
    ViewDim dim = ViewDim::Texture2D;
    Format format = Format::Unknown;               // Unknown: the resource's
    uint32_t first_mip = 0, mips = kAll, first_layer = 0, layers = kAll;   // depth slices for a 3D render target
    uint32_t first_element = 0, elements = kAll;   // buffers; raw views count 4-byte elements
    uint32_t flags = 0;
};

enum class Comparison : uint32_t { Never = 1, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
struct SamplerDesc {
    uint32_t filter = 0x15;                        // D3D11_FILTER
    uint32_t address_u = 3, address_v = 3, address_w = 3;   // 1 wrap, 2 mirror, 3 clamp, 4 border, 5 mirror once
    float mip_bias = 0;
    uint32_t max_anisotropy = 1;
    Comparison comparison = Comparison::Never;
    std::array<float, 4> border{};
    float min_lod = -3.402823466e+38f, max_lod = 3.402823466e+38f;
};
struct TargetBlend { bool enable = false; uint32_t src = 2, dst = 1, op = 1, src_alpha = 2, dst_alpha = 1, op_alpha = 1; uint32_t write_mask = 15; };   // D3D11_BLEND, D3D11_BLEND_OP
struct BlendDesc { bool alpha_to_coverage = false, independent = false; std::array<TargetBlend, kTargets> targets{}; };
struct StencilFace { uint32_t fail = 1, depth_fail = 1, pass = 1; Comparison comparison = Comparison::Always; };                                       // D3D11_STENCIL_OP
struct DepthDesc { bool depth = true, depth_write = true; Comparison comparison = Comparison::Less; bool stencil = false; uint8_t read_mask = 255, write_mask = 255; StencilFace front, back; };
struct RasterDesc { bool wireframe = false; uint32_t cull = 3; bool front_ccw = false; int32_t depth_bias = 0; float depth_bias_clamp = 0, slope_bias = 0; bool depth_clip = true, scissor = false, multisample = false, line_aa = false; };   // cull: 1 none, 2 front, 3 back

struct InputElement { std::string semantic; uint32_t semantic_index = 0; Format format = Format::Unknown; uint32_t slot = 0, offset = kAll /* after the previous one */; bool per_instance = false; uint32_t step = 0; };
struct Attribute { uint32_t location = 0; Format format = Format::Unknown; uint32_t slot = 0, offset = 0; bool per_instance = false; uint32_t step = 0; };   // an element matched with the vertex shader

enum class Topology : uint32_t { Undefined = 0, PointList = 1, LineList = 2, LineStrip = 3, TriangleList = 4, TriangleStrip = 5, LineListAdj = 10, LineStripAdj = 11, TriangleListAdj = 12, TriangleStripAdj = 13 };
enum class IndexSize : uint32_t { Bits16 = 0, Bits32 = 1 };
struct VertexBuffer { ResourceId buffer; uint32_t stride = 0, offset = 0; bool operator==(const VertexBuffer&) const = default; };
struct ConstantRange { ResourceId buffer; uint32_t first = 0, count = 4096; bool operator==(const ConstantRange&) const = default; };                    // in vec4s
struct Viewport { float x = 0, y = 0, width = 0, height = 0, min_depth = 0, max_depth = 1; bool operator==(const Viewport&) const = default; };
struct Rect { int32_t left = 0, top = 0, right = 0, bottom = 0; bool operator==(const Rect&) const = default; };

enum class MapType : uint32_t { Read = 1, Write = 2, ReadWrite = 3, WriteDiscard = 4, WriteNoOverwrite = 5 };
struct Mapped { std::span<std::byte> bytes; uint32_t row_pitch = 0, slice_pitch = 0; };   // empty: failed, or still in use with no_wait
enum class QueryType : uint32_t { Event = 0, Occlusion = 1, Timestamp = 2, TimestampDisjoint = 3, PipelineStatistics = 4, OcclusionPredicate = 5 };
enum ClearFlags : uint32_t { ClearDepth = 1, ClearStencil = 2 };

struct DrawArgs { uint32_t count = 0, instances = 1, first = 0, first_instance = 0; int32_t base_vertex = 0; bool indexed = false; };

}  // namespace nue::d3d11x
