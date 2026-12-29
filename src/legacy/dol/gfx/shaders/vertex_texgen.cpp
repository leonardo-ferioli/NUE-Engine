// The generated texture coordinates, eight of them, each from its own source and with its own matrix.
#include "shaders/vertex.hpp"

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

// (a, b, 1, 1) or (a, b, c, 1). A number that is none counts as 1: games rely on it.
Id VertexShader::source(const Texgen& t) {
    Id parts[3] = {c_.real(0), c_.real(0), c_.real(1)};
    if (t.source != 2) {
        const Id from = attribute(t.source == 0 ? kInPosition : t.source == 1 ? kInNormal : t.source == 3 ? kInBinormal : t.source == 4 ? kInTangent : kInTexture0 + (t.source - 5));
        for (uint32_t i = 0; i < (t.three ? 3u : 2u); ++i) {
            const Id v = c_.part(from, i);
            parts[i] = c_.select_real(c_.m.pure(OpIsNan, c_.m.t_bool(), {v}), c_.real(1), v);
        }
    }
    return c_.vector({parts[0], parts[1], parts[2], c_.real(1)});
}

VertexShader::Coordinate VertexShader::by_matrix(uint32_t n, const Texgen& t) {
    const Id one = c_.real(1), from = source(t), place = matrix_index(1 + n);
    Coordinate at{c_.dot(row(kPositionMatrices, place, 0), from), c_.dot(row(kPositionMatrices, place, 1), from), t.projected ? c_.dot(row(kPositionMatrices, place, 2), from) : one};
    if (key_.dual) {                                                // a second matrix, always 3x4
        Id v = c_.vector({at[0], at[1], at[2]});
        if (post_normalizes(key_.post[n])) v = normalized(v);
        const Id again = with(v, 1);
        for (uint32_t i = 0; i < 3; ++i) at[i] = c_.dot(c_.uniform(kPostMatrices, (post_row(key_.post[n]) + i) & 63), again);
    }
    if (at[2] == one) return at;
    // q = 0: the console does not divide, and the coordinate is halved and kept within -1 and 1 (shadows and skies that games project rely on it)
    const Id none = c_.fequal(at[2], c_.real(0));
    for (uint32_t i = 0; i < 2; ++i) at[i] = c_.select_real(none, c_.fclamp(c_.fmul(at[i], c_.real(0.5f)), -1, 1), at[i]);
    return at;
}

// Another coordinate, moved by the direction of a light as the surface sees it: the difference of two such look-ups is a bump map.
VertexShader::Coordinate VertexShader::emboss(const Texgen& t) {
    const Coordinate& from = coordinates_[t.emboss_source];         // coordinates are made in their order: one that comes later is still 0
    const Id direction = normalized(c_.m.pure(OpFSub, c_.t_real(3), {xyz(c_.uniform(kLights, 5 * t.emboss_light + kPosition)), view3_}));
    const Id s = c_.dot(direction, transformed(attribute(kInBinormal))), t_ = c_.dot(direction, transformed(attribute(kInTangent)));
    if (!from[0]) return {s, t_, c_.real(0)};
    return {c_.fadd(from[0], s), c_.fadd(from[1], t_), from[2]};
}

VertexShader::Coordinate VertexShader::coordinate(uint32_t n) {
    const Texgen t = texgen(key_.texgen[n]);
    if (t.type == 1) return emboss(t);
    if (t.type == 0) return by_matrix(n, t);
    const Color& color = colors_[t.type - 2];                       // red and green of a lit colour: for ramps
    const Id share = c_.real(1.0f / 255.0f);
    return {c_.fmul(c_.to_real(color[0]), share), c_.fmul(c_.to_real(color[1]), share), c_.real(1)};
}

}  // namespace nue::legacy::dol::gx::shaders
