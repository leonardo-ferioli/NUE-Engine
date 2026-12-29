#include "vertex/code.hpp"

#include "vertex/layout.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

// Two operands of one size.
void fit(Val& a, Val& b) {
    if (a.size < b.size) a = spread(a, b.size);
    if (b.size < a.size) b = spread(b, a.size);
}
Val make(uint32_t op, Val a) { return {a.code, a.code->module().pure(op, a.code->type(a.size), {a.id}), a.size}; }
Val make(uint32_t op, Val a, Val b) { fit(a, b); return {a.code, a.code->module().pure(op, a.code->type(a.size), {a.id, b.id}), a.size}; }
Cond test(uint32_t op, Val a, Val b) { fit(a, b); return {a.code, a.code->module().pure(op, a.code->cond_type(a.size), {a.id, b.id}), a.size}; }
Int make(uint32_t op, Int a, Int b) { return {a.code, a.code->module().pure(op, a.code->int_type(a.size), {a.id, b.id}), a.size}; }
Cond test(uint32_t op, Int a, Int b) { return {a.code, a.code->module().pure(op, a.code->cond_type(a.size), {a.id, b.id}), a.size}; }
Cond both(uint32_t op, Cond a, Cond b) { return {a.code, a.code->module().pure(op, a.code->cond_type(a.size), {a.id, b.id}), a.size}; }
Val call(uint32_t function, Val a) { return {a.code, a.code->module().ext(function, a.code->type(a.size), {a.id}), a.size}; }
Val call(uint32_t function, Val a, Val b) { fit(a, b); return {a.code, a.code->module().ext(function, a.code->type(a.size), {a.id, b.id}), a.size}; }

}  // namespace

// ---- the module

Code::Code(uint32_t rows, uint32_t attributes) : rows_(rows), attributes_(attributes) {
    m_.capability(spv::CapShader);
    made_.kind = nue::d3d11x::dxbc::ShaderKind::Vertex;
    const spv::Id array = m_.own_type(spv::OpTypeArray, {type(4), m_.u32(rows)}), block = m_.own_type(spv::OpTypeStruct, {array});
    m_.decorate(array, {spv::DecArrayStride, 16});
    m_.decorate(block, {spv::DecBlock});
    m_.decorate_member(block, 0, {spv::DecOffset, 0});
    buffer_ = m_.global(spv::Uniform, block);
    m_.decorate(buffer_, {spv::DecDescriptorSet, 0});
    m_.decorate(buffer_, {spv::DecBinding, 0});
    nue::d3d11x::ShaderBinding b;
    b.kind = nue::d3d11x::BindingKind::ConstantBuffer;
    b.size = rows * 16;
    made_.bindings.push_back(b);
}

spv::Id Code::splat(uint32_t constant_type, spv::Id scalar, uint32_t size) {
    return size == 1 ? scalar : m_.constant(spv::OpConstantComposite, constant_type, spv::Module::Words(size, scalar));
}
Val Code::number(float v, uint32_t size) { return {this, splat(type(size), m_.f32(v), size), size}; }
Val Code::numbers(float x, float y, float z, float w) { return {this, m_.constant(spv::OpConstantComposite, type(4), {m_.f32(x), m_.f32(y), m_.f32(z), m_.f32(w)}), 4}; }
Val Code::bits(uint32_t v) { return {this, m_.constant(spv::OpConstant, m_.t_float(), {v}), 1}; }
Int Code::integer(int32_t v, uint32_t size) { return {this, splat(int_type(size), m_.i32(v), size), size}; }

Val Code::row(uint32_t n) { return row(integer(int32_t(n))); }
Val Code::row(Int n) {
    const spv::Id where = m_.pure(spv::OpAccessChain, m_.t_ptr(spv::Uniform, type(4)), {buffer_, m_.i32(0), n.id});
    return {this, m_.pure(spv::OpLoad, type(4), {where}), 4};
}

Val Code::attribute(uint32_t n) {
    if (!(attributes_ >> n & 1)) return row(kRowAttributes + n);
    auto [it, fresh] = inputs_.try_emplace(n, 0);
    if (fresh) {
        it->second = m_.global(spv::Input, type(4));
        m_.decorate(it->second, {spv::DecLocation, n});
        nue::d3d11x::ShaderInput in;
        in.semantic = "ATTRIBUTE";
        in.semantic_index = in.location = n;
        in.component_type = 3;
        in.mask = 15;
        made_.inputs.push_back(in);
    }
    return {this, m_.pure(spv::OpLoad, type(4), {it->second}), 4};
}

void Code::store(spv::Id variable, Val v) { m_.op(spv::OpStore, {variable, v.id}); }

// The same position comes out of two shaders that differ in their colours only: a game draws a second pass over the first with "equal" as its depth test.
void Code::position(Val v) {
    const spv::Id out = m_.global(spv::Output, type(4));
    m_.decorate(out, {spv::DecBuiltIn, spv::BiPosition});
    m_.decorate(out, {spv::DecInvariant});
    store(out, v);
}
void Code::point_size(Val v) {
    const spv::Id out = m_.global(spv::Output, type(1));
    m_.decorate(out, {spv::DecBuiltIn, spv::BiPointSize});
    store(out, v);
}
void Code::output(uint32_t location, Val v) {
    const spv::Id out = m_.global(spv::Output, type(4));
    m_.decorate(out, {spv::DecLocation, location});
    store(out, v);
}

nue::d3d11x::TranslatedShader Code::finish() {
    m_.op(spv::OpReturn, {});
    made_.spirv = m_.finish(0);
    return std::move(made_);
}

// ---- values

Val Val::operator[](uint32_t component) const { return size == 1 ? *this : Val{code, code->module().extract(code->type(1), id, component), 1}; }

Val join(std::initializer_list<Val> scalars) {
    Code* code = scalars.begin()->code;
    spv::Module::Words ids;
    for (const Val& s : scalars) ids.push_back(s.id);
    const uint32_t size = uint32_t(ids.size());
    return {code, code->module().construct(code->type(size), ids), size};
}
Val join(const Four& s) { return join({s[0], s[1], s[2], s[3]}); }
Val pick(Val v, std::initializer_list<uint32_t> components) {
    if (components.size() == 1) return v[*components.begin()];
    const uint32_t size = uint32_t(components.size());
    return {v.code, v.code->module().shuffle(v.code->type(size), v.id, v.id, v.size, components), size};
}
Val spread(Val s, uint32_t size) { return size == 1 ? s : Val{s.code, s.code->module().construct(s.code->type(size), spv::Module::Words(size, s.id)), size}; }
Four parts(Val v) { return {v[0], v[1], v[2], v[3]}; }

Val operator+(Val a, Val b) { return make(spv::OpFAdd, a, b); }
Val operator-(Val a, Val b) { return make(spv::OpFSub, a, b); }
Val operator*(Val a, Val b) { return make(spv::OpFMul, a, b); }
Val operator/(Val a, Val b) { return make(spv::OpFDiv, a, b); }
Val operator-(Val a) { return make(spv::OpFNegate, a); }
Val operator+(Val a, float b) { return a + a.code->number(b, a.size); }
Val operator-(Val a, float b) { return a - a.code->number(b, a.size); }
Val operator*(Val a, float b) { return a * a.code->number(b, a.size); }

Cond operator<(Val a, Val b) { return test(spv::OpFOrdLessThan, a, b); }
Cond operator>(Val a, Val b) { return test(spv::OpFOrdGreaterThan, a, b); }
Cond operator>=(Val a, Val b) { return test(spv::OpFOrdGreaterThanEqual, a, b); }
Cond operator==(Val a, Val b) { return test(spv::OpFOrdEqual, a, b); }
Cond operator<(Val a, float b) { return a < a.code->number(b, a.size); }
Cond operator>(Val a, float b) { return a > a.code->number(b, a.size); }
Cond operator>=(Val a, float b) { return a >= a.code->number(b, a.size); }
Cond operator==(Val a, float b) { return a == a.code->number(b, a.size); }
Cond operator|(Cond a, Cond b) { return both(spv::OpLogicalOr, a, b); }
Cond operator&(Cond a, Cond b) { return both(spv::OpLogicalAnd, a, b); }
Cond operator!(Cond a) { return {a.code, a.code->module().pure(spv::OpLogicalNot, a.code->cond_type(a.size), {a.id}), a.size}; }
Cond is_nan(Val a) { return {a.code, a.code->module().pure(spv::OpIsNan, a.code->cond_type(a.size), {a.id}), a.size}; }
Cond is_infinite(Val a) { return {a.code, a.code->module().pure(spv::OpIsInf, a.code->cond_type(a.size), {a.id}), a.size}; }

// SPIR-V 1.0 selects vectors by a vector of conditions only.
Val select(Cond c, Val yes, Val no) {
    fit(yes, no);
    spv::Module& m = c.code->module();
    const spv::Id by = c.size == yes.size ? c.id : m.construct(c.code->cond_type(yes.size), spv::Module::Words(yes.size, c.id));
    return {c.code, m.pure(spv::OpSelect, c.code->type(yes.size), {by, yes.id, no.id}), yes.size};
}
Int select(Cond c, Int yes, Int no) { return {c.code, c.code->module().pure(spv::OpSelect, c.code->int_type(yes.size), {c.id, yes.id, no.id}), yes.size}; }

Val absolute(Val a) { return call(spv::GFAbs, a); }
Val round_down(Val a) { return call(spv::GFloor, a); }
Val cut(Val a) { return call(spv::GTrunc, a); }
Val power_of_two(Val a) { return call(spv::GExp2, a); }
Val logarithm(Val a) { return call(spv::GLog2, a); }
Val square_root(Val a) { return call(spv::GSqrt, a); }
Val inverse_root(Val a) { return call(spv::GInverseSqrt, a); }
Val least(Val a, Val b) { return call(spv::GNMin, a, b); }
Val greatest(Val a, Val b) { return call(spv::GNMax, a, b); }
Val dot(Val a, Val b) { return {a.code, a.code->module().pure(spv::OpDot, a.code->type(1), {a.id, b.id}), 1}; }

// ---- integers

Int bits_of(Val a) { return {a.code, a.code->module().bitcast(a.code->int_type(a.size), a.code->type(a.size), a.id), a.size}; }
Val float_of_bits(Int a) { return {a.code, a.code->module().bitcast(a.code->type(a.size), a.code->int_type(a.size), a.id), a.size}; }
Int to_integer(Val a) { return {a.code, a.code->module().pure(spv::OpConvertFToS, a.code->int_type(a.size), {a.id}), a.size}; }
Val to_float(Int a) { return {a.code, a.code->module().pure(spv::OpConvertSToF, a.code->type(a.size), {a.id}), a.size}; }
Int operator+(Int a, Int b) { return make(spv::OpIAdd, a, b); }
Int operator&(Int a, Int b) { return make(spv::OpBitwiseAnd, a, b); }
Int operator|(Int a, Int b) { return make(spv::OpBitwiseOr, a, b); }
Int operator^(Int a, Int b) { return make(spv::OpBitwiseXor, a, b); }
Int shift_left(Int a, uint32_t by) { return make(spv::OpShiftLeftLogical, a, a.code->integer(int32_t(by), a.size)); }
Int shift_right(Int a, uint32_t by) { return make(spv::OpShiftRightArithmetic, a, a.code->integer(int32_t(by), a.size)); }
Cond operator<(Int a, Int b) { return test(spv::OpSLessThan, a, b); }
Cond operator>=(Int a, Int b) { return test(spv::OpSGreaterThanEqual, a, b); }
Cond operator==(Int a, Int b) { return test(spv::OpIEqual, a, b); }

}  // namespace nue::legacy::xbox::gfx::vtx
