// Reading and writing registers.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;

Id Translator::pick(Id v4, const std::array<uint8_t, 4>& swizzle, uint32_t mask, Num n) {
    Words parts;
    for (uint32_t c = 0; c < 4; ++c) if (mask >> c & 1) parts.push_back(swizzle[c]);
    if (parts.size() == 1) return m_.extract(scalar(n), v4, parts[0]);
    if (parts == Words{0, 1, 2, 3}) return v4;
    return m_.shuffle(vec(n, uint32_t(parts.size())), v4, v4, 4, parts);
}

Id Translator::index_value(const dxbc::OperandIndex& ix) {
    if (ix.relative.empty()) return m_.u32(ix.offset);
    const Id r = load1(ix.relative[0], Num::U);
    return ix.offset ? m_.pure(OpIAdd, m_.t_uint(), {r, m_.u32(ix.offset)}) : r;
}

const Translator::Register& Translator::find(const std::map<uint32_t, Register>& regs, const Operand& o, const char* what) {
    if (o.index.empty()) fail(std::string("no register number for ") + what);
    const auto it = regs.find(o.index.back().offset);
    if (it == regs.end()) fail(std::string("undeclared register ") + what + std::to_string(o.index.back().offset));
    return it->second;
}

// Pointer to the uvec4 variable (or array element) behind r#, x#, v# and o#.
Id Translator::register_pointer(const Operand& o) {
    const Id ptr = m_.t_ptr(Function, vec(Num::U, 4));
    if (o.type == OT::IndexableTemp) {
        if (o.index.size() != 2) fail("x# with one index");
        const auto it = indexable_.find(o.index[0].offset);
        if (it == indexable_.end()) fail("undeclared x#");
        return m_.pure(OpAccessChain, ptr, {it->second.var, index_value(o.index[1])});
    }
    const Register& r = o.type == OT::Temp ? find(temps_, o, "r") : o.type == OT::Input ? find(inputs_, o, "v") : find(outputs_, o, "o");
    const dxbc::OperandIndex& ix = o.index.back();
    if (!r.array) { if (!ix.relative.empty()) fail("relative index on a register without an index range"); return r.var; }
    Id at;
    if (ix.relative.empty()) at = m_.u32(ix.offset - r.base);
    else { at = load1(ix.relative[0], Num::U); if (ix.offset != r.base) at = m_.pure(OpIAdd, m_.t_uint(), {at, m_.u32(ix.offset - r.base)}); }
    return m_.pure(OpAccessChain, ptr, {r.var, at});
}

Id Translator::temp_value(const Operand& o) {
    const Register& r = find(temps_, o, "r");
    Live& l = live_[o.index[0].offset];
    if (!l.value) l.value = m_.op_id(OpLoad, vec(Num::U, 4), {r.var});
    return l.value;
}

void Translator::flush() {
    for (auto& [reg, l] : live_) if (l.dirty) { m_.op(OpStore, {temps_.at(reg).var, l.value}); l.dirty = false; }
}

Id Translator::load_raw(const Operand& o, uint32_t mask) {
    const uint32_t n = bits(mask);
    const auto scalar_value = [&](Id v) { return splat(v, Num::U, n); };
    switch (o.type) {
        case OT::Temp: return pick(temp_value(o), o.swizzle, mask, Num::U);
        case OT::IndexableTemp: case OT::Output:
            return pick(m_.op_id(OpLoad, vec(Num::U, 4), {register_pointer(o)}), o.swizzle, mask, Num::U);
        case OT::Input:
            if (s_.kind == dxbc::ShaderKind::Geometry) {
                if (o.index.size() != 2 || !o.index[1].relative.empty()) fail("geometry shader input form");
                const auto it = gs_inputs_.find(o.index[1].offset);
                if (it == gs_inputs_.end()) fail("undeclared geometry shader input");
                const Id p = m_.pure(OpAccessChain, m_.t_ptr(Input, vec(Num::F, 4)), {it->second, index_value(o.index[0])});
                return pick(cast(m_.op_id(OpLoad, vec(Num::F, 4), {p}), Num::F, Num::U, 4), o.swizzle, mask, Num::U);
            }
            return pick(m_.pure(OpLoad, vec(Num::U, 4), {register_pointer(o)}), o.swizzle, mask, Num::U);
        case OT::ConstantBuffer: {
            if (o.index.size() != 2) fail("constant buffer operand form");
            const auto it = cbuffers_.find(o.index[0].offset);
            if (it == cbuffers_.end()) fail("undeclared constant buffer");
            const Id p = m_.pure(OpAccessChain, m_.t_ptr(Uniform, vec(Num::U, 4)), {it->second.var, m_.u32(0), index_value(o.index[1])});
            return pick(m_.pure(OpLoad, vec(Num::U, 4), {p}), o.swizzle, mask, Num::U);
        }
        case OT::ImmediateConstantBuffer: {
            if (!icb_ || o.index.size() != 1) fail("immediate constant buffer");
            const Id p = m_.pure(OpAccessChain, m_.t_ptr(Private, vec(Num::U, 4)), {icb_, index_value(o.index[0])});
            return pick(m_.pure(OpLoad, vec(Num::U, 4), {p}), o.swizzle, mask, Num::U);
        }
        case OT::InputPrimitiveId: return scalar_value(cast(builtin_input(BiPrimitiveId, Num::I, 1), Num::I, Num::U, 1));
        case OT::InputGsInstanceId: return scalar_value(cast(builtin_input(BiInvocationId, Num::I, 1), Num::I, Num::U, 1));
        case OT::InputThreadIdInGroupFlattened: return scalar_value(builtin_input(BiLocalInvocationIndex, Num::U, 1));
        case OT::InputCoverage: return scalar_value(builtin_input(BiSampleMask, Num::U, 1));
        case OT::InputThreadId: case OT::InputThreadGroupId: case OT::InputThreadIdInGroup: {
            const uint32_t b = o.type == OT::InputThreadId ? BiGlobalInvocationId : o.type == OT::InputThreadGroupId ? BiWorkgroupId : BiLocalInvocationId;
            const Id v = m_.op_id(OpCompositeConstruct, vec(Num::U, 4), {builtin_input(b, Num::U, 3), m_.u32(0)});
            return pick(v, o.swizzle, mask, Num::U);
        }
        default: fail("operand type " + std::to_string(uint32_t(o.type)));
    }
}

Id Translator::load(const Operand& o, uint32_t mask, Num n) {
    const uint32_t count = bits(mask);
    Id v;
    if (o.type == OT::Immediate32) {
        Words parts;
        for (uint32_t c = 0; c < 4; ++c) if (mask >> c & 1) parts.push_back(m_.constant(OpConstant, scalar(n), {o.immediate[o.components == 1 ? 0 : c]}));
        v = count == 1 ? parts[0] : m_.constant(OpConstantComposite, vec(n, count), parts);
    } else v = cast(load_raw(o, mask), Num::U, n, count);
    if (n == Num::F) {
        if (o.absolute) v = m_.ext(GFAbs, vec(n, count), {v});
        if (o.negate) v = m_.op_id(OpFNegate, vec(n, count), {v});
    } else if (o.negate) v = m_.op_id(OpSNegate, vec(n, count), {v});
    return v;
}

static spv::Module::Words overlay(uint32_t mask) { spv::Module::Words w; for (uint32_t c = 0, k = 4; c < 4; ++c) w.push_back(mask >> c & 1 ? k++ : c); return w; }

void Translator::store_masked(Id pointer, uint32_t mask, Id value) {
    if (mask == 15) { m_.op(OpStore, {pointer, value}); return; }
    if (bits(mask) == 1) {
        uint32_t c = 0; while (!(mask >> c & 1)) ++c;
        m_.op(OpStore, {m_.op_id(OpAccessChain, m_.t_ptr(Function, m_.t_uint()), {pointer, m_.u32(c)}), value});
        return;
    }
    const Id old = m_.op_id(OpLoad, vec(Num::U, 4), {pointer});
    m_.op(OpStore, {pointer, m_.shuffle(vec(Num::U, 4), old, value, 4, overlay(mask))});
}

void Translator::store(const Operand& dst, Id value, Num n, bool saturate) {
    if (dst.type == OT::Null) return;
    const uint32_t count = bits(dst.mask);
    if (!count) return;
    if (saturate && n == Num::F) value = m_.ext(GNClamp, vec(n, count), {value, same(m_.f32(0), count, n), same(m_.f32(1), count, n)});
    switch (dst.type) {
        case OT::Temp: {
            value = cast(value, n, Num::U, count);
            Id whole = value;
            if (count == 1) {
                uint32_t c = 0; while (!(dst.mask >> c & 1)) ++c;
                whole = m_.insert(vec(Num::U, 4), temp_value(dst), value, c);
            } else if (count < 4) whole = m_.shuffle(vec(Num::U, 4), temp_value(dst), value, 4, overlay(dst.mask));
            else find(temps_, dst, "r");
            live_[dst.index[0].offset] = {whole, true};
            return;
        }
        case OT::IndexableTemp: case OT::Output: store_masked(register_pointer(dst), dst.mask, cast(value, n, Num::U, count)); return;
        case OT::OutputDepth: case OT::OutputDepthGreaterEqual: case OT::OutputDepthLessEqual: m_.op(OpStore, {depth_var_, cast(value, n, Num::F, 1)}); return;
        case OT::OutputCoverage: m_.op(OpStore, {coverage_var_, cast(value, n, Num::U, 1)}); return;
        default: fail("destination type " + std::to_string(uint32_t(dst.type)));
    }
}

void Translator::store_vec4(const Operand& dst, Id v4, Num n, const std::array<uint8_t, 4>& swizzle, bool saturate) {
    if (dst.type != OT::Null && dst.mask) store(dst, pick(v4, swizzle, dst.mask, n), n, saturate);
}

}  // namespace nue::d3d11x
