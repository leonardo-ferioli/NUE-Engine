#include "vertex/fixed.hpp"

#include "vertex/arithmetic.hpp"
#include "vertex/layout.hpp"

namespace nue::legacy::xbox::gfx::vtx {

Val FixedWriter::transform(uint32_t row, Val v, uint32_t size) {
    if (size == 3) return join({dot(c.row(row), v), dot(c.row(row + 1), v), dot(c.row(row + 2), v)});
    return join({dot(c.row(row), v), dot(c.row(row + 1), v), dot(c.row(row + 2), v), dot(c.row(row + 3), v)});
}

// A weight per matrix. In the odd modes the vertex brings one less, and the last is what the others leave of 1.
Val FixedWriter::skinned(uint32_t first_row, Val v, uint32_t size) {
    if (flags.skin == 0) return transform(first_row, v, size);
    const Val given = c.attribute(1);
    const uint32_t count = flags.matrices();
    Val sum, rest = c.number(1);
    for (uint32_t n = 0; n < count; ++n) {
        const Val weight = n + 1 == count && flags.last_weight_generated() ? rest : given[n];
        rest = rest - weight;
        const Val part = transform(first_row + 8 * n, v, size) * weight;
        sum = n == 0 ? part : sum + part;
    }
    return sum;
}

Val FixedWriter::eye_position() {
    if (!eye_) eye_ = skinned(kConstantModelView, c.attribute(0), 4);
    return *eye_;
}
Val FixedWriter::eye_point() {
    if (!point_) { const Val eye = eye_position(); point_ = pick(eye, {0, 1, 2}) / eye[3]; }
    return *point_;
}
Val FixedWriter::normal() {
    if (!normal_) {
        const Val given = c.attribute(2);
        normal_ = skinned(kConstantModelView + 4, join({given[0], given[1], given[2], c.number(0)}), 3);
        if (flags.normalize) normal_ = unit(*normal_);
    }
    return *normal_;
}

namespace {

// The composite matrix leads to pixels, with the viewport's scale in it; its offset is added after the division. It includes the modelview matrix, except with skinning.
Val pixel_position(FixedWriter& f) {
    Code& c = f.c;
    const Val clip = f.transform(kConstantComposite, f.flags.skin ? f.eye_position() : c.attribute(0), 4), w = divisor(clip[3]);
    const Val pixel = pick(clip, {0, 1}) / w + pick(c.row(kConstantViewportOffset), {0, 1});
    return join({pixel[0], pixel[1], clip[2], w});
}

// The size of a point shrinks with its distance: 1 / sqrt(A + B d + C d^2), scaled and moved between two limits.
Val point_size(FixedWriter& f) {
    Code& c = f.c;
    if (!f.flags.point_parameters) return c.row(kRowPointSize)[0];
    const Val curve = c.row(kRowPointCurve), limits = c.row(kRowPointLimits);
    const Val eye = pick(f.transform(kConstantModelView, c.attribute(0), 4), {0, 1, 2}), square = dot(eye, eye), distance = square_root(square);
    const Val size = (reciprocal_root(curve[0] + curve[1] * distance + curve[2] * square) + limits[0]) * curve[3] + limits[1];
    return least(greatest(size, limits[2]), limits[3]);
}

Val fog_distance(FixedWriter& f) {
    Code& c = f.c;
    const auto planar = [&] { const Val plane = c.row(kConstantFogPlane); return dot(pick(plane, {0, 1, 2}), f.eye_point()) + plane[3]; };
    switch (f.flags.fog_from) {
        case FogFrom::SpecularAlpha: return c.attribute(4)[3];
        case FogFrom::Radial: return square_root(dot(f.eye_point(), f.eye_point()));
        case FogFrom::Planar: return planar();
        case FogFrom::PlanarAbsolute: return absolute(planar());
        case FogFrom::Coordinate: break;
    }
    return c.attribute(5)[0];
}

// Without lighting the colours pass through; the back ones only while the two sides are not told apart.
void pass_colors(FixedWriter& f, Results& r) {
    Code& c = f.c;
    const Val black = c.numbers(0, 0, 0, 1);
    r.diffuse = c.attribute(3);
    r.specular = c.attribute(4);
    r.back_diffuse = f.flags.two_sided ? black : c.attribute(7);
    r.back_specular = f.flags.two_sided ? black : c.attribute(8);
}

Val add_colors(Val color, Val added) { return join({color[0] + added[0], color[1] + added[1], color[2] + added[2], color[3]}); }

// Lit specular goes into the first colour, unless the fragment shader is to have it apart; then what the vertex brought as its second colour stays there.
void join_specular(FixedWriter& f, Results& r) {
    if (!f.flags.specular || f.flags.separate_specular) return;
    if (f.flags.lighting) {
        r.diffuse = add_colors(r.diffuse, r.specular);
        r.back_diffuse = add_colors(r.back_diffuse, r.back_specular);
        r.specular = f.c.attribute(4);
        r.back_specular = f.flags.two_sided ? f.c.attribute(4) : f.c.attribute(8);
    }
}

}  // namespace

nue::d3d11x::TranslatedShader fixed_shader(const Flags& flags) {
    Code code(kRowsOfFixed, flags.attributes);
    FixedWriter f(code, flags);
    Results r;
    r.position = pixel_position(f);
    if (flags.lighting) f.light(r); else pass_colors(f, r);
    join_specular(f, r);
    if (flags.fog != Fog::Off) r.fog_distance = fog_distance(f);
    r.point_size = point_size(f);
    for (uint32_t stage = 0; stage < 4; ++stage) r.texture[stage] = f.texture(stage);
    finish(code, flags, r);
    return code.finish();
}

}  // namespace nue::legacy::xbox::gfx::vtx
