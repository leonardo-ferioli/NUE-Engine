// Constant buffers, textures, samplers, storage views and group shared memory: what the shader declares, how it uses it, and the binding each one gets.
#include "spirv/translator.hpp"
#include <algorithm>

namespace nue::d3d11x {
using namespace spv;

void Translator::declare_resources() {
    for (const In& in : s_.instructions) {
        const auto slot = [&] { return in.operands.at(0).index.at(0).offset; };
        const auto ret = [&] { return dxbc::ReturnType(in.extra.at(0) & 15); };
        Resource r;
        switch (in.op) {
            case Op::dcl_constant_buffer: {
                const Operand& o = in.operands.at(0);
                r.slot = slot();
                r.vec4s = o.index.size() > 1 && o.index[1].offset ? o.index[1].offset : 4096;   // 0: size unknown to the compiler
                r.kind = r.vec4s * 16 > o_.max_uniform_range ? BindingKind::ConstantBufferStorage : BindingKind::ConstantBuffer;
                cbuffers_[r.slot] = r;
                break;
            }
            case Op::dcl_sampler: r.slot = slot(); r.kind = BindingKind::Sampler; samplers_[r.slot] = r; break;
            case Op::dcl_resource:
                r.slot = slot(); r.dim = Dim(in.token >> 11 & 31); r.ret = ret();
                r.kind = r.dim == Dim::Buffer ? BindingKind::TexelBuffer : BindingKind::Texture; textures_[r.slot] = r; break;
            case Op::dcl_resource_raw: r.slot = slot(); r.dim = Dim::RawBuffer; r.kind = BindingKind::StorageRead; textures_[r.slot] = r; break;
            case Op::dcl_resource_structured: r.slot = slot(); r.dim = Dim::StructuredBuffer; r.stride = in.extra.at(0); r.kind = BindingKind::StorageRead; textures_[r.slot] = r; break;
            case Op::dcl_uav_typed:
                r.slot = slot(); r.dim = Dim(in.token >> 11 & 31); r.ret = ret();
                r.kind = r.dim == Dim::Buffer ? BindingKind::StorageTexelBuffer : BindingKind::StorageTexture; uavs_[r.slot] = r; break;
            case Op::dcl_uav_raw: r.slot = slot(); r.dim = Dim::RawBuffer; r.kind = BindingKind::StorageBuffer; uavs_[r.slot] = r; break;
            case Op::dcl_uav_structured: r.slot = slot(); r.dim = Dim::StructuredBuffer; r.stride = in.extra.at(0); r.kind = BindingKind::StorageBuffer; uavs_[r.slot] = r; break;
            case Op::dcl_tgsm_raw: case Op::dcl_tgsm_structured: {
                Shared g;
                const uint32_t bytes = in.op == Op::dcl_tgsm_raw ? in.extra.at(0) : in.extra.at(0) * in.extra.at(1);
                if (bytes == 0 || bytes > 32768) fail("group shared memory size");
                g.stride = in.op == Op::dcl_tgsm_raw ? 0 : in.extra[0]; g.words = (bytes + 3) / 4;
                g.var = m_.global(Workgroup, m_.t_array(m_.t_uint(), g.words));
                shared_[slot()] = g;
                break;
            }
            default: break;
        }
    }
    scan_uses();
    finish_bindings();
}

Translator::Resource& Translator::resource(const Operand& o) {
    auto& from = o.type == OT::Resource ? textures_ : o.type == OT::UnorderedAccess ? uavs_ : samplers_;
    if (o.type != OT::Resource && o.type != OT::UnorderedAccess && o.type != OT::Sampler) fail("resource operand");
    const auto it = from.find(o.index.at(0).offset);
    if (it == from.end()) fail("undeclared resource");
    return it->second;
}

void Translator::scan_uses() {
    for (const In& in : s_.instructions) {
        switch (in.op) {
            case Op::sample_c: case Op::sample_c_lz: case Op::gather4_c: resource(in.operands.at(2)).comparison = resource(in.operands.at(3)).comparison = true; break;
            case Op::gather4_po_c: resource(in.operands.at(3)).comparison = resource(in.operands.at(4)).comparison = true; break;
            case Op::ld_uav_typed: resource(in.operands.at(2)).read = true; break;
            case Op::store_uav_typed: case Op::store_raw: case Op::store_structured: if (in.operands.at(0).type == OT::UnorderedAccess) resource(in.operands[0]).written = true; break;
            case Op::imm_atomic_alloc: case Op::imm_atomic_consume: { Resource& r = resource(in.operands.at(1)); r.counter = r.written = true; break; }
            default:
                if (in.op >= Op::atomic_and && in.op <= Op::imm_atomic_umin) {
                    const Operand& o = in.operands.at(in.op >= Op::imm_atomic_iadd ? 1 : 0);
                    if (o.type == OT::UnorderedAccess) { Resource& r = resource(o); r.atomic = r.written = true; }
                }
        }
    }
}

Id Translator::image_type(const Resource& r, bool storage) {
    uint32_t dim = 1, arrayed = 0, ms = 0;   // 2D
    switch (r.dim) {
        case Dim::Buffer: dim = 5; m_.capability(storage ? CapImageBuffer : CapSampledBuffer); break;
        case Dim::Texture1DArray: arrayed = 1; [[fallthrough]];
        case Dim::Texture1D: dim = 0; m_.capability(storage ? CapImage1D : CapSampled1D); break;
        case Dim::Texture2DArray: arrayed = 1; break;
        case Dim::Texture2D: break;
        case Dim::Texture2DMSArray: arrayed = 1; [[fallthrough]];
        case Dim::Texture2DMS: ms = 1; if (storage) m_.capability(CapStorageImageMultisample); break;
        case Dim::Texture3D: dim = 2; break;
        case Dim::TextureCubeArray: arrayed = 1; m_.capability(storage ? CapImageCubeArray : CapSampledCubeArray); [[fallthrough]];
        case Dim::TextureCube: dim = 3; break;
        default: fail("texture dimension " + std::to_string(uint32_t(r.dim)));
    }
    const Num n = number(r.ret);
    uint32_t format = 0;
    if (storage) {
        // Shader model 5 reads and exchanges only one-channel 32-bit images, so the format is known. Writes work with any format.
        if (r.read || r.atomic) format = n == Num::U ? 33 : n == Num::I ? 24 : 3;
        else m_.capability(CapStorageImageWriteWithoutFormat);
    }
    return m_.type(OpTypeImage, {scalar(n), dim, r.comparison ? 1u : 0u, arrayed, ms, storage ? 2u : 1u, format});
}

// A buffer block with one array: vec4s != 0 -> uvec4[vec4s], else uint[].
Id Translator::buffer_variable(bool uniform, uint32_t vec4s, bool read_only, uint32_t binding) {
    const Id array = vec4s ? m_.own_type(OpTypeArray, {vec(Num::U, 4), m_.u32(vec4s)}) : m_.own_type(OpTypeRuntimeArray, {m_.t_uint()});
    m_.decorate(array, {DecArrayStride, vec4s ? 16u : 4u});
    const Id block = m_.own_type(OpTypeStruct, {array});
    m_.decorate(block, {uniform ? DecBlock : DecBufferBlock});
    m_.decorate_member(block, 0, {DecOffset, 0});
    if (read_only && !uniform) m_.decorate_member(block, 0, {DecNonWritable});
    const Id var = m_.global(Uniform, block);
    m_.decorate(var, {DecDescriptorSet, o_.descriptor_set}); m_.decorate(var, {DecBinding, binding});
    return var;
}

void Translator::finish_bindings() {
    uint32_t next = o_.first_binding;
    const auto report = [&](const Resource& r, BindingKind kind, uint32_t size) {
        out_.bindings.push_back({kind, r.slot, next, r.dim, r.ret, size, r.comparison, r.written});
        return next++;
    };
    for (auto& [slot, r] : cbuffers_) {
        r.var = buffer_variable(r.kind == BindingKind::ConstantBuffer, r.vec4s, true, report(r, r.kind, r.vec4s * 16));
        if (o_.names) m_.name(r.var, "b" + std::to_string(slot));
    }
    const auto opaque = [&](Resource& r, Id type, const char* prefix) {
        r.type = type; r.var = m_.global(UniformConstant, type);
        m_.decorate(r.var, {DecDescriptorSet, o_.descriptor_set}); m_.decorate(r.var, {DecBinding, report(r, r.kind, 0)});
        if (o_.names) m_.name(r.var, prefix + std::to_string(r.slot));
    };
    for (auto& [slot, r] : textures_) {
        if (r.kind == BindingKind::StorageRead) r.var = buffer_variable(false, 0, true, report(r, r.kind, r.stride));
        else opaque(r, image_type(r, false), "t");
    }
    for (auto& [slot, r] : samplers_) opaque(r, m_.type(OpTypeSampler, {}), "s");
    for (auto& [slot, r] : uavs_) {
        if (r.kind == BindingKind::StorageBuffer) r.var = buffer_variable(false, 0, false, report(r, r.kind, r.stride));
        else { opaque(r, image_type(r, true), "u"); if (!r.read && !r.atomic) m_.decorate(r.var, {DecNonReadable}); }
        if (r.counter) r.counter_var = buffer_variable(false, 0, false, report(r, BindingKind::StorageCounter, 4));
    }
}

}  // namespace nue::d3d11x
