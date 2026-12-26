// Texture reads and queries.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;
static constexpr std::array<uint8_t, 4> kIdentity{0, 1, 2, 3};

Translator::Shape Translator::shape(Dim d) {
    switch (d) {
        case Dim::Buffer: case Dim::Texture1D: return {1, 1, false};
        case Dim::Texture2D: case Dim::Texture2DMS: return {2, 2, false};
        case Dim::Texture3D: return {3, 3, false};
        case Dim::TextureCube: return {3, 0, false};
        case Dim::Texture1DArray: return {2, 1, true};
        case Dim::Texture2DArray: case Dim::Texture2DMSArray: return {3, 2, true};
        case Dim::TextureCubeArray: return {4, 0, true};
        default: fail("texture shape");
    }
}
static uint32_t low(uint32_t n) { return (1u << n) - 1; }

Id Translator::sampled(const Resource& t, const Operand& sampler) {
    if (t.kind != BindingKind::Texture) fail("sampling something that is not a texture");
    const Id image = m_.pure(OpLoad, t.type, {t.var}), s = m_.pure(OpLoad, m_.type(OpTypeSampler, {}), {resource(sampler).var});
    return m_.pure(OpSampledImage, m_.type(OpTypeSampledImage, {t.type}), {image, s});
}

void Translator::offset_operand(const In& in, const Shape& sh, uint32_t& flags, Words& args) {
    const auto& o = in.texel_offset;
    if (!sh.offsets || (!o[0] && !o[1] && !o[2])) return;
    Words parts; for (uint32_t i = 0; i < sh.offsets; ++i) parts.push_back(m_.i32(o[i]));
    flags |= IoConstOffset;
    args.push_back(sh.offsets == 1 ? parts[0] : m_.constant(OpConstantComposite, vec(Num::I, sh.offsets), parts));
}

void Translator::sample(const In& in) {
    const Operand& target = in.operands.at(2);
    const Resource& t = resource(target);
    const Shape sh = shape(t.dim);
    const Id coord = load(in.operands.at(1), low(sh.coords), Num::F);
    const bool pixel = s_.kind == dxbc::ShaderKind::Pixel, compare = in.op == Op::sample_c || in.op == Op::sample_c_lz;
    // Implicit derivatives exist in pixel shaders only; elsewhere the largest mip is read, as Direct3D does.
    const bool implicit = pixel && (in.op == Op::sample || in.op == Op::sample_b || in.op == Op::sample_c);
    uint32_t flags = 0;
    Words args;   // image operands in the order of their bits
    if (in.op == Op::sample_b && pixel) { flags |= IoBias; args.push_back(load1(in.operands.at(4), Num::F)); }
    else if (in.op == Op::sample_l) { flags |= IoLod; args.push_back(load1(in.operands.at(4), Num::F)); }
    else if (in.op == Op::sample_d) {
        const uint32_t n = sh.coords - (sh.array ? 1 : 0);
        flags |= IoGrad; args.push_back(load(in.operands.at(4), low(n), Num::F)); args.push_back(load(in.operands.at(5), low(n), Num::F));
    } else if (!implicit) { flags |= IoLod; args.push_back(m_.f32(0)); }
    offset_operand(in, sh, flags, args);
    Words w{sampled(t, in.operands.at(3)), coord};
    if (compare) w.push_back(load1(in.operands.at(4), Num::F));
    if (flags) { w.push_back(flags); w.insert(w.end(), args.begin(), args.end()); }
    const Num n = number(t.ret);
    if (compare) {
        const Id v = m_.op_id(implicit ? OpImageSampleDrefImplicitLod : OpImageSampleDrefExplicitLod, m_.t_float(), w);
        store_vec4(in.operands[0], splat(v, Num::F, 4), Num::F, target.swizzle, in.saturate);
    } else store_vec4(in.operands[0], m_.op_id(implicit ? OpImageSampleImplicitLod : OpImageSampleExplicitLod, vec(n, 4), w), n, target.swizzle, in.saturate);
}

void Translator::gather(const In& in) {
    const bool programmable = in.op == Op::gather4_po || in.op == Op::gather4_po_c, compare = in.op == Op::gather4_c || in.op == Op::gather4_po_c;
    const size_t at = programmable ? 3 : 2;
    const Operand &target = in.operands.at(at), &samp = in.operands.at(at + 1);
    const Resource& t = resource(target);
    const Shape sh = shape(t.dim);
    uint32_t flags = 0;
    Words args;
    if (programmable) { m_.capability(CapImageGatherExtended); flags |= IoOffset; args.push_back(load(in.operands.at(2), low(sh.offsets), Num::I)); }
    else offset_operand(in, sh, flags, args);
    Words w{sampled(t, samp), load(in.operands.at(1), low(sh.coords), Num::F), compare ? load1(in.operands.at(at + 2), Num::F) : m_.u32(samp.swizzle[0])};
    if (flags) { w.push_back(flags); w.insert(w.end(), args.begin(), args.end()); }
    const Num n = number(t.ret);
    store_vec4(in.operands[0], m_.op_id(compare ? OpImageDrefGather : OpImageGather, vec(n, 4), w), n, target.swizzle, in.saturate);
}

void Translator::fetch(const In& in) {
    const Operand& target = in.operands.at(2);
    const Resource& t = resource(target);
    const Shape sh = shape(t.dim);
    uint32_t flags = 0;
    Words args;
    const bool ms = t.dim == Dim::Texture2DMS || t.dim == Dim::Texture2DMSArray;
    if (t.dim != Dim::Buffer && !ms) { flags |= IoLod; args.push_back(load1(in.operands.at(1), Num::I, 3)); }
    offset_operand(in, sh, flags, args);
    if (ms) { flags |= IoSample; args.push_back(load1(in.operands.at(3), Num::I)); }
    Words w{m_.pure(OpLoad, t.type, {t.var}), load(in.operands.at(1), low(sh.coords), Num::I)};
    if (flags) { w.push_back(flags); w.insert(w.end(), args.begin(), args.end()); }
    const Num n = number(t.ret);
    store_vec4(in.operands[0], m_.op_id(OpImageFetch, vec(n, 4), w), n, target.swizzle, in.saturate);
}

void Translator::query(const In& in) {
    const Operand& d = in.operands.at(0);
    if (in.op == Op::lod) {
        m_.capability(CapImageQuery);
        const Resource& t = resource(in.operands.at(2));
        const Shape sh = shape(t.dim);
        const Id v = m_.op_id(OpImageQueryLod, vec(Num::F, 2), {sampled(t, in.operands.at(3)), load(in.operands.at(1), low(sh.coords - (sh.array ? 1 : 0)), Num::F)});
        store_vec4(d, m_.op_id(OpCompositeConstruct, vec(Num::F, 4), {v, m_.f32(0), m_.f32(0)}), Num::F, in.operands[2].swizzle);
        return;
    }
    const auto finish = [&](const Words& parts, const Operand& target, uint32_t reciprocal) {   // four uints -> what the instruction returns
        const uint32_t type = in.token >> 11 & 3;   // resinfo: 0 float, 1 reciprocal, 2 uint. sample_info, bufinfo: see the callers
        Id v = m_.op_id(OpCompositeConstruct, vec(Num::U, 4), parts);
        if (type == 2) { store_vec4(d, v, Num::U, target.swizzle); return; }
        v = m_.op_id(OpConvertUToF, vec(Num::F, 4), {v});
        if (type == 1 && reciprocal) {
            const Id r = m_.op_id(OpFDiv, vec(Num::F, 4), {same(m_.f32(1), 4, Num::F), v});
            Words w{r, v}; for (uint32_t i = 0; i < 4; ++i) w.push_back(i < reciprocal ? i : i + 4);
            v = m_.op_id(OpVectorShuffle, vec(Num::F, 4), w);
        }
        store_vec4(d, v, Num::F, target.swizzle);
    };
    if (in.op == Op::resinfo) {
        m_.capability(CapImageQuery);
        const Operand& target = in.operands.at(2);
        const Resource& t = resource(target);
        const Shape sh = shape(t.dim);
        const bool cube = t.dim == Dim::TextureCube || t.dim == Dim::TextureCubeArray, ms = t.dim == Dim::Texture2DMS || t.dim == Dim::Texture2DMSArray;
        const uint32_t n = cube ? sh.coords - 1 : sh.coords;
        const Id image = m_.pure(OpLoad, t.type, {t.var});
        const bool plain = t.kind != BindingKind::Texture || ms;
        const Id size = plain ? m_.op_id(OpImageQuerySize, vec(Num::U, n), {image}) : m_.op_id(OpImageQuerySizeLod, vec(Num::U, n), {image, load1(in.operands.at(1), Num::U)});
        Words parts;
        for (uint32_t i = 0; i < 3; ++i) parts.push_back(i >= n ? m_.u32(0) : n == 1 ? size : m_.op_id(OpCompositeExtract, m_.t_uint(), {size, i}));
        parts.push_back(plain ? m_.u32(1) : m_.op_id(OpImageQueryLevels, m_.t_uint(), {image}));
        finish(parts, target, n - (sh.array ? 1 : 0));
        return;
    }
    if (in.op == Op::bufinfo) {
        const Operand& target = in.operands.at(1);
        const Resource& t = resource(target);
        Id v;
        if (t.kind == BindingKind::StorageRead || t.kind == BindingKind::StorageBuffer) {
            v = m_.op_id(OpArrayLength, m_.t_uint(), {t.var, 0});
            v = t.stride ? m_.op_id(OpUDiv, m_.t_uint(), {v, m_.u32(t.stride / 4)}) : m_.op_id(OpShiftLeftLogical, m_.t_uint(), {v, m_.u32(2)});
        } else { m_.capability(CapImageQuery); v = m_.op_id(OpImageQuerySize, m_.t_uint(), {m_.pure(OpLoad, t.type, {t.var})}); }
        store_vec4(d, splat(v, Num::U, 4), Num::U, kIdentity);
        return;
    }
    if (in.op == Op::sample_info && in.operands.at(1).type == OT::Resource) {
        m_.capability(CapImageQuery);
        const Resource& t = resource(in.operands[1]);
        const Id n = m_.op_id(OpImageQuerySamples, m_.t_uint(), {m_.pure(OpLoad, t.type, {t.var})});
        const Id v = m_.op_id(OpCompositeConstruct, vec(Num::U, 4), {n, m_.u32(0), m_.u32(0), m_.u32(0)});
        if (in.token >> 11 & 1) store_vec4(d, v, Num::U, in.operands[1].swizzle);
        else store_vec4(d, m_.op_id(OpConvertUToF, vec(Num::F, 4), {v}), Num::F, in.operands[1].swizzle);
        return;
    }
    if (in.op == Op::sample_pos && in.operands.at(1).type == OT::Resource) return sample_position(in);
    fail("query opcode " + std::to_string(uint32_t(in.op)));
}

// Where a sample is, from the centre of the pixel. Direct3D and Vulkan name the same standard positions, in sixteenths of a pixel; there is no instruction that asks the
// device for them, so they come from a table: 1, 2, 4, 8 and 16 samples one after the other, the first of n samples at n - 1.
void Translator::sample_position(const In& in) {
    static constexpr int8_t kPositions[31][2] = {{0, 0}, {4, 4}, {-4, -4}, {-2, -6}, {6, -2}, {-6, 2}, {2, 6}, {1, -3}, {-1, 3}, {5, 1}, {-3, -5}, {-5, 5}, {-7, -1}, {3, 7}, {7, -7},
                                                  {1, 1}, {-1, -3}, {-3, 2}, {4, -1}, {-5, -2}, {2, 5}, {5, 3}, {3, -5}, {-2, 6}, {0, -7}, {-4, -6}, {-6, 4}, {-8, 0}, {7, -4}, {6, 7}, {-7, -8}};
    m_.capability(CapImageQuery);
    const Id row = vec(Num::F, 4), integer = m_.t_uint(), boolean = m_.t_bool();
    if (!positions_) {
        Words rows;
        for (const auto& p : kPositions) rows.push_back(m_.constant(OpConstantComposite, row, {m_.f32(float(p[0]) / 16), m_.f32(float(p[1]) / 16), m_.f32(0), m_.f32(0)}));
        const Id t = m_.t_array(row, 31);
        positions_ = m_.global(Private, t, m_.constant(OpConstantComposite, t, rows));
    }
    const Operand& target = in.operands[1];
    const Resource& t = resource(target);
    const Id index = load1(in.operands.at(2), Num::U), count = m_.op_id(OpImageQuerySamples, integer, {m_.pure(OpLoad, t.type, {t.var})});
    const Id exists = m_.op_id(OpLogicalAnd, boolean, {m_.op_id(OpULessThan, boolean, {index, count}), m_.op_id(OpULessThan, boolean, {count, m_.u32(17)})});
    const Id at = m_.op_id(OpSelect, integer, {exists, m_.op_id(OpISub, integer, {m_.op_id(OpIAdd, integer, {count, index}), m_.u32(1)}), m_.u32(0)});   // a sample that is not there: zeros
    store_vec4(in.operands[0], m_.op_id(OpLoad, row, {m_.op_id(OpAccessChain, m_.t_ptr(Private, row), {positions_, at})}), Num::F, target.swizzle, in.saturate);
}

bool Translator::sampling(const In& in) {
    switch (in.op) {
        case Op::sample: case Op::sample_b: case Op::sample_l: case Op::sample_d: case Op::sample_c: case Op::sample_c_lz: sample(in); return true;
        case Op::gather4: case Op::gather4_c: case Op::gather4_po: case Op::gather4_po_c: gather(in); return true;
        case Op::ld: case Op::ld_ms: fetch(in); return true;
        case Op::lod: case Op::resinfo: case Op::bufinfo: case Op::sample_info: case Op::sample_pos: query(in); return true;
        default: return false;
    }
}

}  // namespace nue::d3d11x
