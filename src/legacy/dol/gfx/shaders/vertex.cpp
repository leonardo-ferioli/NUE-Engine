#include "shaders/vertex.hpp"

#include <cstddef>
#include <utility>

namespace nue::legacy::dol::gx {

d3d11x::TranslatedShader make_vertex_shader(const VertexKey& key) { return shaders::VertexShader(key).make(); }

namespace shaders {
using namespace spirv;

namespace {
struct Attribute { const char* semantic; uint32_t index, type, count; };                             // type: 1 uint, 3 float
constexpr std::array<Attribute, 16> kAttributes{{
    {"POSITION", 0, 3, 3}, {"MATRICES", 0, 1, 1}, {"MATRICES", 1, 1, 2}, {"NORMAL", 0, 3, 3}, {"BINORMAL", 0, 3, 3}, {"TANGENT", 0, 3, 3}, {"COLOR", 0, 3, 4}, {"COLOR", 1, 3, 4},
    {"TEXCOORD", 0, 3, 2}, {"TEXCOORD", 1, 3, 2}, {"TEXCOORD", 2, 3, 2}, {"TEXCOORD", 3, 3, 2}, {"TEXCOORD", 4, 3, 2}, {"TEXCOORD", 5, 3, 2}, {"TEXCOORD", 6, 3, 2}, {"TEXCOORD", 7, 3, 2},
}};
constexpr UniformMember kMembers[] = {                              // in the order of VertexShader::Member
    {offsetof(VertexUniforms, projection), 4, false},      {offsetof(VertexUniforms, viewport), 1, false},      {offsetof(VertexUniforms, position_matrices), 64, false},
    {offsetof(VertexUniforms, normal_matrices), 32, false}, {offsetof(VertexUniforms, post_matrices), 64, false}, {offsetof(VertexUniforms, lights), 40, false},
    {offsetof(VertexUniforms, ambient), 2, false},         {offsetof(VertexUniforms, material), 2, false},
};
}  // namespace

VertexShader::VertexShader(const VertexKey& key) : key_(key), c_(kVertex) {
    out_.kind = d3d11x::dxbc::ShaderKind::Vertex;
    c_.uniforms(0, kMembers);
    out_.bindings.push_back({d3d11x::BindingKind::ConstantBuffer, 0, 0, d3d11x::dxbc::ResourceDim::Unknown, d3d11x::dxbc::ReturnType::None, uint32_t(sizeof(VertexUniforms)), false, false});
}

Id VertexShader::attribute(uint32_t location) {
    Id& value = attributes_[location];
    if (!value) {
        const Attribute& a = kAttributes[location];
        value = c_.input(location, c_.m.t_vec(a.type == 1 ? c_.m.t_uint() : c_.m.t_float(), a.count));
        out_.inputs.push_back({a.semantic, a.index, location, a.type, (1u << a.count) - 1});
    }
    return value;
}

Id VertexShader::matrix_index(uint32_t which) {
    Module& m = c_.m;
    // gx::Vertex: four of them in the first word, four in the second, one in the third
    const Id word = which < 4 ? attribute(kInMatrices) : m.extract(m.t_uint(), attribute(kInMatricesMore), which < 8 ? 0 : 1);
    const uint32_t shift = 8 * (which % 4);
    return m.pure(OpBitwiseAnd, m.t_uint(), {shift ? m.pure(OpShiftRightLogical, m.t_uint(), {word, m.u32(shift)}) : word, m.u32(63)});
}

Id VertexShader::row(Member matrices, Id first, uint32_t n) {
    Module& m = c_.m;
    Id index = n ? m.pure(OpIAdd, m.t_uint(), {first, m.u32(n)}) : first;
    if (n) index = m.pure(OpBitwiseAnd, m.t_uint(), {index, m.u32(matrices == kNormalMatrices ? 31 : 63)});
    return c_.uniform_at(matrices, index);
}

Id VertexShader::with(Id v3, float w) { return c_.vector({c_.part(v3, 0), c_.part(v3, 1), c_.part(v3, 2), c_.real(w)}); }
Id VertexShader::xyz(Id v4) { return c_.m.shuffle(c_.t_real(3), v4, v4, 4, {0, 1, 2}); }

Id VertexShader::transformed(Id direction) {
    Module& m = c_.m;
    // The normal matrices are the first half of the position matrices' numbers: the console leaves the upper bit of the index out
    const Id first = m.pure(OpBitwiseAnd, m.t_uint(), {matrix_index(0), m.u32(31)}), v = with(direction, 0);
    return c_.vector({c_.dot(row(kNormalMatrices, first, 0), v), c_.dot(row(kNormalMatrices, first, 1), v), c_.dot(row(kNormalMatrices, first, 2), v)});
}

Id VertexShader::normalized(Id v3, Id otherwise) {
    Module& m = c_.m;
    const Id square = c_.dot(v3, v3), none = c_.fequal(square, c_.real(0));
    const Id inverse = c_.select_real(none, c_.real(0), c_.ext(GInverseSqrt, c_.t_real(), {c_.select_real(none, c_.real(1), square)}));
    const Id unit = m.pure(OpVectorTimesScalar, c_.t_real(3), {v3, inverse});
    if (!otherwise) return unit;
    const Id all = m.pure(OpCompositeConstruct, m.t_vec(m.t_bool(), 3), {none, none, none});
    return m.pure(OpSelect, c_.t_real(3), {all, otherwise, unit});
}

void VertexShader::write_position() {
    Module& m = c_.m;
    Id clip[4];
    for (uint32_t i = 0; i < 4; ++i) clip[i] = c_.dot(c_.uniform(kProjection, i), view_);
    const Id viewport = c_.uniform(kViewport);
    const auto moved = [&](uint32_t i) { return c_.fadd(clip[i], c_.fmul(clip[3], c_.part(viewport, i))); };
    const Id depth = c_.fadd(c_.fmul(clip[2], c_.part(viewport, 2)), c_.fmul(clip[3], c_.part(viewport, 3)));
    const Id position = c_.builtin_output(BiPosition, c_.t_real(4));
    m.decorate(position, {DecInvariant});                           // games draw a surface twice and test for equal depth: every shader has to give the same one
    m.op(OpStore, {position, c_.vector({moved(0), moved(1), depth, clip[3]})});
}

d3d11x::TranslatedShader VertexShader::make() {
    Module& m = c_.m;
    const Id place = matrix_index(0), position = with(attribute(kInPosition), 1);
    view3_ = c_.vector({c_.dot(row(kPositionMatrices, place, 0), position), c_.dot(row(kPositionMatrices, place, 1), position), c_.dot(row(kPositionMatrices, place, 2), position)});
    view_ = with(view3_, 1);
    write_position();

    // A coordinate can be made of a lit colour that TEV does not get, so the count does not say everything
    for (uint32_t i = 0; i < 2; ++i) {
        bool read = i < key_.color_count;
        for (uint32_t n = 0; n < key_.texgen_count; ++n) read |= texgen(key_.texgen[n]).type == 2 + i;
        if (read) colors_[i] = lit(i, true, i < key_.color_count);
    }
    const Id share = c_.real(1.0f / 255.0f);
    for (uint32_t i = 0; i < 2; ++i) {
        Id parts[4];
        for (uint32_t c = 0; c < 4; ++c) parts[c] = i < key_.color_count ? c_.fmul(c_.to_real(colors_[i][c]), share) : c_.real(0);
        m.op(OpStore, {c_.output(i, c_.t_real(4)), c_.vector({parts[0], parts[1], parts[2], parts[3]})});
    }
    for (uint32_t n = 0; n < key_.texgen_count; ++n) coordinates_[n] = coordinate(n);
    for (uint32_t n = 0; n < key_.passed; ++n) {
        const Coordinate zero{c_.real(0), c_.real(0), c_.real(0)}, &from = n < key_.texgen_count ? coordinates_[n] : zero;
        m.op(OpStore, {c_.output(2 + n, c_.t_real(3)), c_.vector({from[0], from[1], from[2]})});
    }
    m.op(OpReturn, {});
    out_.spirv = c_.finish();
    return std::move(out_);
}

}  // namespace shaders
}  // namespace nue::legacy::dol::gx
