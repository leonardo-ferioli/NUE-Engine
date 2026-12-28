// What a shader uses it has to declare: a driver without validation takes the module and draws nothing, or draws on one card and not on the next.
#include "check/check.hpp"

#include <initializer_list>

namespace nue::legacy::spirv::detail {
namespace {

// Capabilities that bring others along: pairs of one and what it includes (the "implicitly declares" column of the specification).
constexpr uint32_t kIncludes[][2] = {
    {CapShader, 0}, {CapGeometry, CapShader}, {3, CapShader}, {23, 3}, {CapGeometryPointSize, CapGeometry}, {CapImageGatherExtended, CapShader}, {CapStorageImageMultisample, CapShader},
    {28, CapShader}, {29, CapShader}, {30, CapShader}, {31, CapShader}, {CapClipDistance, CapShader}, {CapCullDistance, CapShader}, {CapImageCubeArray, CapSampledCubeArray},
    {CapSampleRateShading, CapShader}, {36, CapSampledRect}, {CapSampledRect, CapShader}, {40, CapShader}, {41, CapShader}, {42, CapShader}, {CapImage1D, CapSampled1D},
    {CapSampledCubeArray, CapShader}, {CapImageBuffer, CapSampledBuffer}, {CapImageMSArray, CapShader}, {49, CapShader}, {CapImageQuery, CapShader}, {CapDerivativeControl, CapShader},
    {52, CapShader}, {53, CapShader}, {54, CapGeometry}, {CapStorageImageReadWithoutFormat, CapShader}, {CapStorageImageWriteWithoutFormat, CapShader}, {CapMultiViewport, CapGeometry},
    {CapDrawParameters, CapShader}, {CapDemoteToHelperInvocation, CapShader},
};
constexpr uint32_t kShaderLayer = 69, kShaderViewportIndex = 70, kShaderViewportIndexLayer = 5254;

struct Declared {
    const Program& p;
    std::set<uint32_t> all;

    explicit Declared(const Program& program) : p(program), all(program.capabilities) {
        for (bool grew = true; grew;) {
            grew = false;
            for (const auto& [one, other] : kIncludes) if (all.contains(one) && all.insert(other).second) grew = true;
        }
    }
    void need(uint32_t at, const std::string& what, std::initializer_list<uint32_t> any_of) const {
        std::string names;
        for (const uint32_t c : any_of) {
            if (all.contains(c)) return;
            const char* name = isa::name_of('C', c);
            names += (names.empty() ? "" : " or ") + (name ? std::string(name) : std::to_string(c));
        }
        fail(at, what + " needs the capability " + names);
    }
    void need_extension(uint32_t at, const std::string& what, const char* extension, uint32_t part_since) const {
        if (p.version < part_since && !p.extensions.contains(extension)) fail(at, what + " needs the extension " + extension);
    }
};

void image(const Declared& d, const Type& t, uint32_t at) {
    const bool storage = t.sampled == 2;
    const std::string what = "OpTypeImage: this image";
    if (t.dim == 0) d.need(at, what, {storage ? uint32_t(CapImage1D) : uint32_t(CapSampled1D)});
    if (t.dim == 4) d.need(at, what, {storage ? 36u : uint32_t(CapSampledRect)});
    if (t.dim == 5) d.need(at, what, {storage ? uint32_t(CapImageBuffer) : uint32_t(CapSampledBuffer)});
    if (t.dim == 6) d.need(at, what, {40});
    if (t.dim == 3 && t.arrayed) d.need(at, what, {storage ? uint32_t(CapImageCubeArray) : uint32_t(CapSampledCubeArray)});
    if (storage && t.multisampled) d.need(at, what, {CapStorageImageMultisample});
}

void builtin(const Declared& d, const Leaf& l) {
    const std::string what = "OpVariable: this built-in variable";
    switch (l.builtin) {
        case BiClipDistance: d.need(l.at, what, {CapClipDistance}); break;
        case BiCullDistance: d.need(l.at, what, {CapCullDistance}); break;
        case BiPrimitiveId: case BiInvocationId: d.need(l.at, what, {CapGeometry, 3}); break;
        case BiLayer: d.need(l.at, what, {CapGeometry, kShaderLayer, kShaderViewportIndexLayer}); break;
        case BiViewportIndex: d.need(l.at, what, {CapMultiViewport, kShaderViewportIndex, kShaderViewportIndexLayer}); break;
        case BiSampleId: case BiSamplePosition: d.need(l.at, what, {CapSampleRateShading}); break;
        case BiBaseVertex: case BiBaseInstance:
            d.need(l.at, what, {CapDrawParameters});
            d.need_extension(l.at, what, "SPV_KHR_shader_draw_parameters", 0x10300);
            break;
        default: break;
    }
}

void instruction(const Declared& d, const Instruction& in, std::vector<isa::Piece>& pieces) {
    const Program& p = d.p;
    const std::string name = isa::op_name(in.op);
    if (const isa::OpInfo* info = isa::find(in.op); info && info->capability) d.need(in.at, name, {info->capability});
    if (in.op == OpDemoteToHelperInvocation || in.op == OpIsHelperInvocation) d.need_extension(in.at, name, "SPV_EXT_demote_to_helper_invocation", 0x10600);
    if (in.op == OpTerminateInvocation) d.need_extension(in.at, name, "SPV_KHR_terminate_invocation", 0x10600);
    if (in.op == OpImageRead || in.op == OpImageWrite) {
        const Type& t = p.type_of(in.args[0]);
        if (t.format == 0 && t.dim != 6) d.need(in.at, name + " of an image without a format", {in.op == OpImageRead ? uint32_t(CapStorageImageReadWithoutFormat) : uint32_t(CapStorageImageWriteWithoutFormat)});
    }
    if (in.op < OpImageSampleImplicitLod || in.op > OpImageWrite) return;
    isa::cut({p.words.data() + in.at, size_t(p.words[in.at] >> 16)}, pieces);
    for (const isa::Piece& piece : pieces) {
        if (piece.kind != 'M') continue;
        const uint32_t mask = p.words[in.at + piece.at];
        if (mask & (IoOffset | IoConstOffsets)) d.need(in.at, name + " with an offset that is no constant, or four", {CapImageGatherExtended});
        if (mask & IoMinLod) d.need(in.at, name + " with MinLod", {42});
    }
}

}  // namespace

void check_capabilities(const Program& p) {
    const Declared d(p);
    d.need(p.entry_at, "OpEntryPoint: a shader", {p.model == kGeometry ? uint32_t(CapGeometry) : uint32_t(CapShader)});
    for (const Type& t : p.types) {
        const uint32_t at = p.ids[t.id].at;
        if (t.kind == Kind::Image) image(d, t, at);
        if (t.kind == Kind::Pointer && t.storage == StorageBuffer) d.need_extension(at, "OpTypePointer: storage class StorageBuffer", "SPV_KHR_storage_buffer_storage_class", 0x10300);
    }
    for (const Variable& v : p.variables) for (const Leaf& l : v.leaves) builtin(d, l);
    std::vector<isa::Piece> pieces;
    for (const Routine& r : p.routines) for (const Instruction& in : r.code) instruction(d, in, pieces);
}

}  // namespace nue::legacy::spirv::detail
