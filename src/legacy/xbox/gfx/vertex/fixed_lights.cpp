// Eight lights of three kinds on one or two sides. Direct3D multiplies a light's colour with the material's before the chip gets it, so the lights' colours in the constants
// are products already; a colour of the vertex takes part only where the colour material says so. The formulas of the spot's cone and of the highlight are those of NVIDIA's
// patent US 6417851: both are (x + L) / (M x + N), with three numbers that Direct3D fits to its falloff and its power.
#include "vertex/arithmetic.hpp"
#include "vertex/fixed.hpp"
#include "vertex/layout.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

// What one light does to one side: factors of its three colours.
struct Factors { Val ambient, diffuse, specular; };

struct Side {
    const Materials& materials;
    uint32_t first_color;                                           // of the light's rows
    Val normal, curve;                                              // L, M, N of the highlight
    Val first, second;                                              // the sums so far: diffuse and ambient; highlights
};

Val vertex_color(FixedWriter& f, Source from) { return pick(f.c.attribute(from == Source::Specular ? 4 : 3), {0, 1, 2}); }
Val tinted(FixedWriter& f, Source from, Val color) { return from == Source::Material ? color : times(color, vertex_color(f, from)); }

// (x + L) / (M x + N) between two limits. A divisor of 0 gives the greater one, and one below 0 nothing, as does an x that does not reach -L.
Val rational(Val x, Val curve, float most) {
    Code& c = *x.code;
    const Val above = x + curve[0], below = curve[1] * x + curve[2], zero = c.number(0);
    const Val quotient = least(greatest(above / below, zero), c.number(most));
    const Val value = select(below > 0.0f, quotient, select(below == 0.0f, c.number(most), zero));
    return select(above > 0.0f, value, zero);
}

// Where a side begins before any light. With everything from the material, Direct3D has put "ambient times the scene's, plus emission" into the scene's row. When the vertex
// gives one of the two, the emission row holds what its colour is multiplied with; when it gives both, that is the ambient one.
Val start_color(FixedWriter& f, const Materials& m, Val scene, Val emission) {
    const Val rest = pick(emission, {0, 1, 2});
    if (m.emission != Source::Material && m.ambient != Source::Material) return vertex_color(f, m.emission) + vertex_color(f, m.ambient) * rest;
    const Val sum = pick(scene, {0, 1, 2});
    if (m.emission != Source::Material) return sum + vertex_color(f, m.emission) * rest;
    if (m.ambient != Source::Material) return sum + vertex_color(f, m.ambient) * rest;
    return sum;
}
Val alpha(FixedWriter& f, const Materials& m, Val scene) {
    return m.diffuse == Source::Material ? scene[3] : f.c.attribute(m.diffuse == Source::Diffuse ? 3 : 4)[3];
}

void add_light(FixedWriter& f, Side& s, uint32_t rows, Val strength, Val toward, Val half) {
    Code& c = f.c;
    const Val zero = c.number(0);
    const Val facing = greatest(dot(s.normal, toward), zero), mirrored = greatest(dot(s.normal, half), zero);
    const Val highlight = select(facing > 0.0f, rational(mirrored, s.curve, 10000.0f), zero);
    const auto color = [&](uint32_t n) { return pick(c.row(rows + s.first_color + n), {0, 1, 2}); };
    // The strength is infinite where a light without a constant attenuation touches the vertex: only a black light gives nothing there.
    s.first = s.first + tinted(f, s.materials.ambient, times(color(0), strength)) + tinted(f, s.materials.diffuse, times(times(color(1), strength), facing));
    s.second = s.second + tinted(f, s.materials.specular, times(times(color(2), strength), highlight));
}

}  // namespace

void FixedWriter::light(Results& r) {
    const Val zero = c.number(0, 3), one = c.number(1);
    std::array<Side, 2> sides{{
        {flags.front, kLightRowAmbient, normal(), c.row(kRowSpecular), start_color(*this, flags.front, c.row(kRowSceneAmbient), c.row(kRowEmission)), zero},
        {flags.back, kLightRowBackAmbient, -normal(), c.row(kRowBackSpecular), start_color(*this, flags.back, c.row(kRowBackSceneAmbient), c.row(kRowBackEmission)), zero},
    }};
    const size_t lit = flags.two_sided ? 2 : 1;

    Val viewer;                                                     // from the vertex to the eye
    if (flags.local_eye) { const Val eye = c.row(kConstantEyePosition); viewer = unit(pick(eye, {0, 1, 2}) / eye[3] - eye_point()); }

    for (uint32_t n = 0; n < 8; ++n) {
        const uint32_t rows = kRowLights + kLightRows * n;
        const Light kind = flags.lights[n];
        if (kind == Light::Off) continue;
        Val strength = one, toward, half;
        if (kind == Light::Infinite) {
            toward = pick(c.row(rows + kLightRowDirection), {0, 1, 2});             // a unit vector: constants.cpp made it one
            half = flags.local_eye ? unit(toward + viewer) : pick(c.row(rows + kLightRowHalf), {0, 1, 2});
        } else {
            const Val place = c.row(rows + kLightRowPosition), attenuation = c.row(rows + kLightRowAttenuation);
            const Val way = pick(place, {0, 1, 2}) - eye_point(), square = dot(way, way), distance = square_root(square);
            toward = unit(way);
            half = flags.local_eye ? unit(toward + viewer) : toward;
            strength = reciprocal(attenuation[0] + attenuation[1] * distance + attenuation[2] * square);
            if (kind == Light::Spot) {
                const Val direction = c.row(rows + kLightRowSpotDirection), inside = dot(pick(direction, {0, 1, 2}), toward) + direction[3];
                const Val cone = select(inside >= 1.0f, one, rational(inside, c.row(rows + kLightRowSpotFalloff), 1.0f));
                strength = times(strength, select(inside > 0.0f, cone, c.number(0)));
            }
            strength = select(place[3] >= distance, strength, c.number(0));         // the range
        }
        for (size_t side = 0; side < lit; ++side) add_light(*this, sides[side], rows, strength, toward, half);
    }

    const auto finished = [](Val color, Val a) { return join({color[0], color[1], color[2], a}); };
    const Val second_alpha = c.attribute(4)[3];
    r.diffuse = finished(sides[0].first, alpha(*this, flags.front, c.row(kRowSceneAmbient)));
    r.specular = finished(sides[0].second, second_alpha);
    r.back_diffuse = flags.two_sided ? finished(sides[1].first, alpha(*this, flags.back, c.row(kRowBackSceneAmbient))) : c.attribute(7);
    r.back_specular = flags.two_sided ? finished(sides[1].second, second_alpha) : c.attribute(8);
}

}  // namespace nue::legacy::xbox::gfx::vtx
