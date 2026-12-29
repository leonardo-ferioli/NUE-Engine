// The fixed function as formulas in plain C++ and in doubles, read from the registers and from the rows of the constants: what the tests of the generated shaders compare
// with. Nothing here comes from vertex/: a mistake there would have to be made twice.
#pragma once
#include "test_vertex_words.hpp"

namespace xbox_test {

using D3 = std::array<double, 3>;
using D4 = std::array<double, 4>;

inline D4 wide(const Vec4& v) { return {v[0], v[1], v[2], v[3]}; }
inline D3 xyz(const D4& v) { return {v[0], v[1], v[2]}; }
inline double dot(const D3& a, const D3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline D3 added(const D3& a, const D3& b, double factor = 1) { return {a[0] + b[0] * factor, a[1] + b[1] * factor, a[2] + b[2] * factor}; }
inline double length(const D3& v) { return std::sqrt(dot(v, v)); }
inline D3 unit(const D3& v) { const double l = length(v); return l > 0 ? D3{v[0] / l, v[1] / l, v[2] / l} : D3{0, 0, 0}; }
inline double product(double a, double b) { return a == 0 || b == 0 ? 0 : a * b; }
inline double within(double v, double least, double most) { return std::min(std::max(v, least), most); }

struct FixedVertex {
    std::array<double, 2> pixel{};                                  // before it is cut to 1/16
    double depth = 0, w = 0, point_size = 0, fog_distance = 0, fog = 1;
    D4 diffuse{}, specular{}, back_diffuse{}, back_specular{};
    std::array<D4, 4> texture{};
};

class Formulas {
public:
    Formulas(const KelvinState& state, const std::array<Vec4, 16>& vertex) : s(state) { for (uint32_t n = 0; n < 16; ++n) a[n] = wide(vertex[n]); }

    FixedVertex compute() {
        using namespace nue::legacy::xbox::gfx;
        FixedVertex out;
        eye = blended(0x08, a[0]);
        point = {eye[0] / eye[3], eye[1] / eye[3], eye[2] / eye[3]};
        normal = xyz(blended(0x0C, {a[2][0], a[2][1], a[2][2], 0}));
        if (s.on(kNormalize)) normal = unit(normal);

        const D4 clip = by_rows(0, s.get(kSkinMode) ? eye : a[0]);
        out.w = (clip[3] < 0 ? -1 : 1) * within(std::fabs(clip[3]), 0x1p-64, 0x1p64);
        out.pixel = {clip[0] / out.w + row(0x3B)[0], clip[1] / out.w + row(0x3B)[1]};
        out.depth = clip[2];
        out.point_size = size_of_point();
        for (uint32_t stage = 0; stage < 4; ++stage) out.texture[stage] = coordinates(stage);
        fog(out);
        colors(out);
        return out;
    }

private:
    D4 row(uint32_t n) const { return wide(s.constants[n]); }
    D3 three(uint32_t method) const { return {s.getf(method), s.getf(method + 4), s.getf(method + 8)}; }
    D4 by_rows(uint32_t first, const D4& v) const {
        D4 out{};
        for (uint32_t n = 0; n < 4; ++n) for (uint32_t k = 0; k < 4; ++k) out[n] += row(first + n)[k] * v[k];
        return out;
    }
    D4 blended(uint32_t first, const D4& v) const {
        const uint32_t mode = s.get(nue::legacy::xbox::gfx::kSkinMode);
        if (!mode) return by_rows(first, v);
        const uint32_t matrices = mode <= 2 ? 2 : mode <= 4 ? 3 : 4;
        D4 weight = a[1], out{};
        if (mode & 1) { weight[matrices - 1] = 1; for (uint32_t n = 0; n + 1 < matrices; ++n) weight[matrices - 1] -= weight[n]; }
        for (uint32_t n = 0; n < matrices; ++n) { const D4 part = by_rows(first + 8 * n, v); for (uint32_t k = 0; k < 4; ++k) out[k] += weight[n] * part[k]; }
        return out;
    }

    double size_of_point() const {
        using namespace nue::legacy::xbox::gfx;
        if (!s.on(kPointParametersEnable)) return within(s.get(kPointSize) / 8.0, 1, 63.875);
        const auto p = [&](uint32_t n) { return double(s.getf(kPointParameters + 4 * n)); };
        const double d = length(xyz(by_rows(0x08, a[0]))), size = (1 / std::sqrt(std::fabs(p(0) + p(1) * d + p(2) * d * d)) + p(6)) * p(3) + p(7);
        const double least = std::min(p(7), 63.875);
        return within(size, least, std::min(p(3) + least, 63.875));
    }

    D4 coordinates(uint32_t stage) const {
        using namespace nue::legacy::xbox::gfx;
        const D3 way = s.on(kTexGenView) ? D3{0, 0, 1} : unit(xyz(eye)), thrown = added(way, normal, -2 * dot(way, normal));
        D4 t = a[9 + stage];
        for (uint32_t n = 0; n < 4; ++n) {
            const auto along = [&](const D4& v) { const D4 plane = row(0x40 + 8 * stage + n); return plane[0] * v[0] + plane[1] * v[1] + plane[2] * v[2] + plane[3] * v[3]; };
            switch (s.get(kTexGen + 0x10 * stage + 4 * n)) {
                case 0x2400: t[n] = along(eye); break;
                case 0x2401: t[n] = along(a[0]); break;
                case 0x2402: if (n < 2) t[n] = thrown[n] / (2 * std::sqrt(thrown[0] * thrown[0] + thrown[1] * thrown[1] + (thrown[2] + 1) * (thrown[2] + 1))) + 0.5; break;
                case 0x8511: if (n < 3) t[n] = normal[n]; break;
                case 0x8512: if (n < 3) t[n] = thrown[n]; break;
                default: break;
            }
        }
        return s.on(kTextureMatrixEnable + 4 * stage) ? by_rows(0x44 + 8 * stage, t) : t;
    }

    void fog(FixedVertex& out) const {
        using namespace nue::legacy::xbox::gfx;
        if (!s.on(kFogEnable)) return;
        const double plane = dot(xyz(row(0x39)), point) + row(0x39)[3];
        const uint32_t from = s.get(kFogSource), mode = s.get(kFogMode);
        const double d = out.fog_distance = from == 0 ? a[4][3] : from == 1 ? length(point) : from == 2 ? plane : from == 3 ? std::fabs(plane) : a[5][0];
        const double sum = s.getf(kFogParameters) + d * s.getf(kFogParameters + 4), linear = sum - 1, at = sum - 1.5;
        const double most = std::numeric_limits<float>::max();
        out.fog = mode == 0x2601 ? linear : mode == 0x804 ? std::fabs(linear) : mode == 0x800 ? std::exp2(16 * at) : mode == 0x802 ? std::exp2(-16 * std::fabs(at)) : std::exp2(-32 * at * at);
        out.fog = within(out.fog, -most, most);
    }

    // ---- light
    D3 tinted(uint32_t source, const D3& color) const {             // 0 the material's colour, which is in `color` already; 1 and 2 the vertex's first and second
        if (!source) return color;
        const D4& v = a[source == 1 ? 3 : 4];
        return {product(color[0], v[0]), product(color[1], v[1]), product(color[2], v[2])};
    }
    static double rational(double x, const D3& k, double most) {    // (x + L) / (M x + N)
        const double above = x + k[0], below = k[1] * x + k[2];
        return above <= 0 || below < 0 ? 0 : below == 0 ? most : std::min(above / below, most);
    }

    void side(bool back, D4& first, D4& second) const {
        using namespace nue::legacy::xbox::gfx;
        const uint32_t material = s.get(kColorMaterial) >> (back ? 8 : 0) & 0xFF, emission = material & 3, ambient = material >> 2 & 3, diffuse = material >> 4 & 3, specular = material >> 6;
        const D3 n = back ? D3{-normal[0], -normal[1], -normal[2]} : normal, scene = three(back ? kBackSceneAmbient : kSceneAmbient), factor = three(back ? kBackMaterialEmission : kMaterialEmission);
        const D3 white{1, 1, 1};
        D3 sum = !emission && !ambient ? scene : !ambient ? added(scene, tinted(emission, factor)) : !emission ? added(scene, tinted(ambient, factor)) : added(tinted(emission, white), tinted(ambient, factor));
        D3 shine{};
        const D3 viewer = unit(added({row(0x38)[0] / row(0x38)[3], row(0x38)[1] / row(0x38)[3], row(0x38)[2] / row(0x38)[3]}, point, -1));
        const bool local_eye = s.get(kLightControl) >> 16 & 1;
        for (uint32_t light = 0; light < 8; ++light) {
            const uint32_t kind = s.get(kLightMask) >> 2 * light & 3, at = 0x80 * light;
            if (!kind) continue;
            D3 toward = unit(three(kLightDirection + at)), half = local_eye ? unit(added(toward, viewer)) : three(kLightHalfVector + at);
            double strength = 1;
            if (kind != 1) {
                const D3 way = added(three(kLightPosition + at), point, -1), fade = three(kLightAttenuation + at);
                const double d = length(way), sum_of_three = fade[0] + fade[1] * d + fade[2] * d * d;
                toward = unit(way);
                half = local_eye ? unit(added(toward, viewer)) : toward;
                strength = d > s.getf(kLightRange + at) ? 0 : 1 / sum_of_three;
                if (kind == 3) {
                    const double inside = dot(three(kLightSpotDirection + at), toward) + s.getf(kLightSpotDirection + at + 12);
                    strength = product(strength, inside <= 0 ? 0 : inside >= 1 ? 1 : rational(inside, three(kLightSpotFalloff + at), 1));
                }
            }
            const double facing = std::max(dot(n, toward), 0.0);
            const double highlight = facing > 0 ? rational(std::max(dot(n, half), 0.0), three(back ? kBackSpecularParameters : kSpecularParameters), 10000) : 0;
            const uint32_t own = back ? kBackLight + 0x40 * light : kLightAmbient + at;
            const auto scaled = [&](uint32_t method, double by) { const D3 c = three(method); return D3{product(c[0], by), product(c[1], by), product(c[2], by)}; };
            sum = added(added(sum, tinted(ambient, scaled(own, strength))), tinted(diffuse, scaled(own + 12, product(strength, facing))));
            shine = added(shine, tinted(specular, scaled(own + 24, product(strength, highlight))));
        }
        first = {sum[0], sum[1], sum[2], diffuse == 0 ? s.getf(back ? kBackMaterialAlpha : kMaterialAlpha) : a[diffuse == 1 ? 3 : 4][3]};
        second = {shine[0], shine[1], shine[2], a[4][3]};
    }

    void colors(FixedVertex& out) const {
        using namespace nue::legacy::xbox::gfx;
        const bool lit = s.on(kLightingEnable), both = s.on(kTwoSidedLighting), shiny = s.on(kSpecularEnable), apart = s.get(kLightControl) & 1;
        out.diffuse = a[3];
        out.specular = a[4];
        if (both) out.back_diffuse = out.back_specular = {0, 0, 0, 1}; else { out.back_diffuse = a[7]; out.back_specular = a[8]; }
        if (lit) {
            side(false, out.diffuse, out.specular);
            if (both) side(true, out.back_diffuse, out.back_specular);
            if (shiny && !apart) {
                for (uint32_t n = 0; n < 3; ++n) { out.diffuse[n] += out.specular[n]; out.back_diffuse[n] += out.back_specular[n]; }
                out.specular = a[4];
                out.back_specular = both ? a[4] : a[8];
            }
        }
        for (D4* second : {&out.specular, &out.back_specular}) {
            if (!shiny) *second = {0, 0, 0, 1};
            else if (!(s.get(kLightControl) >> 17 & 1)) (*second)[3] = 1;
        }
        for (D4* color : {&out.diffuse, &out.specular, &out.back_diffuse, &out.back_specular}) for (double& c : *color) c = std::isnan(c) ? 1 : within(c, 0, 1);
    }

    const KelvinState& s;
    std::array<D4, 16> a;
    D4 eye{};
    D3 point{}, normal{};
};

// ---- comparing

// `what`: null says nothing about a difference.
inline bool close_to(const Vec4& shader, const D4& formula, double tolerance, const char* what) {
    bool same = true;
    for (uint32_t n = 0; n < 4; ++n) same = same && std::fabs(shader[n] - formula[n]) <= tolerance * std::max(1.0, std::fabs(formula[n]));
    if (same || !what) return same;
    std::printf("  %s\n", what);
    print("shader", shader);
    std::printf("    formula: %.9g %.9g %.9g %.9g\n", formula[0], formula[1], formula[2], formula[3]);
    return false;
}

// One pixel coordinate, where the shader's is cut to 1/16: a difference in the last digits before the cut may be a whole step after it.
inline bool near_step(double shader, double formula) {
    const double steps = formula * 16, cut = std::trunc(steps) / 16, error = 2e-3 + 1e-5 * std::fabs(formula);
    if (std::fabs(shader - cut) < error) return true;
    return std::fabs(steps - std::round(steps)) < 16 * error && std::fabs(shader - formula) < 1.0 / 16 + error;
}

inline bool same_vertex(const Ran& shader, const FixedVertex& formula, bool say = true) {
    constexpr double width = 640, height = 480, depth = 16777215;
    const auto what = [&](const char* name) { return say ? name : nullptr; };
    const Vec4& p = shader.position;
    bool same = std::fabs(p[3] - formula.w) <= 1e-4 * std::fabs(formula.w) && std::fabs(p[2] * depth - formula.depth) <= 1e-4 * std::fabs(formula.depth) + 8;
    same = same && near_step((p[0] / p[3] + 1.0) * width / 2, formula.pixel[0]) && near_step((1.0 - p[1] / p[3]) * height / 2, formula.pixel[1]);
    if (!same && say) { print("position of the shader", p); std::printf("    formula: pixel %.9g %.9g, depth %.9g, w %.9g\n", formula.pixel[0], formula.pixel[1], formula.depth, formula.w); }
    if (std::fabs(shader.point_size - formula.point_size) > 1e-3) { same = false; if (say) std::printf("  point size %g, not %g\n", double(shader.point_size), formula.point_size); }
    same = close_to(shader.out.at(0), formula.diffuse, 1e-3, what("diffuse")) && same;
    same = close_to(shader.out.at(1), formula.specular, 1e-3, what("specular")) && same;
    same = close_to(shader.out.at(2), formula.back_diffuse, 1e-3, what("back diffuse")) && same;
    same = close_to(shader.out.at(3), formula.back_specular, 1e-3, what("back specular")) && same;
    same = close_to(shader.out.at(4), {formula.fog, formula.fog_distance, 0, 1}, 1e-3, what("fog")) && same;
    for (uint32_t n = 0; n < 4; ++n) same = close_to(shader.out.at(5 + n), formula.texture[n], 1e-3, what("texture coordinate")) && same;
    return same;
}

// ---- states

inline void set_row(KelvinState& s, uint32_t n, const Vec4& v) { s.constants[n] = v; }

// Everything that is a number, at random and within reason: matrices, planes, lights, materials, fog. Nothing is on.
inline KelvinState random_fixed_state(Random& random) {
    using namespace nue::legacy::xbox::gfx;
    KelvinState s;
    set(s, kVertexMode, 4);                                         // the fixed function, with the whole constant memory
    for (auto& row : s.constants) row = random.vector(-1, 1);
    for (uint32_t n = 0; n < 2; ++n) for (uint32_t k = 0; k < 4; ++k) s.constants[n][k] = random.between(-60, 60);
    s.constants[2] = random.vector(-1e6f, 1e6f);
    s.constants[3] = {random.between(-0.1f, 0.1f), random.between(-0.1f, 0.1f), random.between(-0.1f, 0.1f), 4};
    for (uint32_t n = 0; n < 4; ++n) {                              // four modelview matrices; behind each, its inverse
        for (uint32_t k = 0; k < 3; ++k) s.constants[8 + 8 * n + k][3] = random.between(-4, 4);
        s.constants[11 + 8 * n] = {0, 0, 0, 1};
    }
    s.constants[0x38] = {random.between(-9, 9), random.between(-9, 9), random.between(-9, 9), 2};   // the eye
    s.constants[0x3B] = {320.53125f, 240.53125f, 0, 0};
    const auto fill = [&](uint32_t method, uint32_t count, float low, float high) { for (; count; --count, method += 4) setf(s, method, random.between(low, high)); };
    const auto curve = [&](uint32_t method) {                       // of a highlight or a cone, 1 at 1
        const float l = random.between(-0.9f, 0), m = random.between(-9, 0);
        setf(s, method, {l, m, 1 + l - m});
    };
    fill(kSceneAmbient, 3, 0, 0.2f);
    fill(kMaterialEmission, 3, 0, 0.2f);
    fill(kBackSceneAmbient, 3, 0, 0.2f);
    fill(kBackMaterialEmission, 3, 0, 0.2f);
    fill(kMaterialAlpha, 1, 0, 1);
    fill(kBackMaterialAlpha, 1, 0, 1);
    curve(kSpecularParameters);
    curve(kBackSpecularParameters);
    for (uint32_t light = 0; light < 8; ++light) {
        const uint32_t at = 0x80 * light;
        fill(kLightAmbient + at, 3, 0, 0.1f);
        fill(kLightDiffuse + at, 3, 0, 0.5f);
        fill(kLightSpecular + at, 3, 0, 0.5f);
        fill(kBackLight + 0x40 * light, 3, 0, 0.1f);
        fill(kBackLight + 0x40 * light + 12, 6, 0, 0.5f);
        fill(kLightRange + at, 1, 4, 14);
        fill(kLightHalfVector + at, 3, -1, 1);
        fill(kLightDirection + at, 3, -1, 1);
        fill(kLightPosition + at, 3, -7, 7);
        fill(kLightAttenuation + at, 3, 0.05f, 0.4f);
        curve(kLightSpotFalloff + at);
        fill(kLightSpotDirection + at, 3, -1, 1);
        fill(kLightSpotDirection + at + 12, 1, 0, 0.6f);
    }
    setf(s, kFogParameters, {random.between(1.2f, 1.8f), random.between(-0.05f, 0.05f), 0});
    setf(s, kPointParameters, {random.between(0.1f, 1), random.between(0, 0.3f), random.between(0, 0.1f), random.between(5, 40), 0, 0, random.between(-0.1f, 0.1f), random.between(1, 8)});
    set(s, kPointSize, 8 + random.below(500));
    return s;
}
inline std::array<Vec4, 16> random_fixed_vertex(Random& random) {
    std::array<Vec4, 16> a;
    for (Vec4& v4 : a) v4 = random.vector(0, 1);
    a[0] = random.vector(-3, 3);
    a[0][3] = 1;
    a[2] = random.vector(-1, 1);
    for (uint32_t n = 9; n < 13; ++n) a[n] = random.vector(-2, 2);
    return a;
}

}  // namespace xbox_test
