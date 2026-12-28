// stress.hlsl, written again in C++: a loop with break and continue, a switch, integers, bits, every way to read a texture, derivatives, two targets and depth.
#include "translated.hpp"

using namespace translated;

namespace {

struct Parameters { float a[4], b[4]; int32_t i[4]; uint32_t u[4]; };
struct Light { float position[4], colour[3]; uint32_t kind; };
struct Pixel { std::array<float, 4> position; std::array<float, 3> n; std::array<float, 2> uv; std::array<float, 4> np; };      // position: as SV_Position is, w not its reciprocal

constexpr Parameters kParameters = {{0.5f, -0.25f, 0.3f, 0.6f}, {0.75f, -1.5f, 2.25f, 0.1f}, {3, 5, 2, 4}, {5, 0x00f04512, 9, 0x80401000}};
constexpr uint32_t kRaw[] = {11, 1000, 13, 14};
constexpr ImageSize kLayers = {64, 32, 1, 6, 5, 1}, kShadow = {64, 64, 1, 1, 7, 1};

struct Result { std::vector<double> colour; std::array<uint32_t, 4> id{}; double depth = 0; };

struct Reference {
    const Parameters& p;
    const std::vector<Light>& lights;
    const std::array<Pixel, 4>& quad;
    const Pixel& at;

    // What the shader's texture functions ask for.
    SampleRequest here(uint32_t dimension = 1) const {
        SampleRequest r;
        r.dimension = dimension;
        r.at = {at.uv[0], at.uv[1]};
        return r;
    }
    SampleRequest with_changes() const {
        SampleRequest r = here();
        r.has_gradient = true;
        for (size_t c = 0; c < 2; ++c) { r.dx[c] = quad[1].uv[c] - quad[0].uv[c]; r.dy[c] = quad[2].uv[c] - quad[0].uv[c]; }
        return r;
    }
    static SampleRequest layer(SampleRequest r, float number) { r.arrayed = true; r.at[2] = number; return r; }
    static SampleRequest texel(uint32_t dimension, float x, float y, float z) { SampleRequest r; r.dimension = dimension; r.at = {x, y, z}; r.fetch = true; return r; }

    void light_up(std::array<double, 4>& sum) const {
        static constexpr double kernel[4][4] = {{1, 0, 0, 0.5}, {0, 1, 0, 0.25}, {0, 0, 1, 0.125}, {1, 1, 1, 0.0625}};
        for (uint32_t k = 0; k < p.u[0]; ++k) {
            const Light& l = lights[k];
            if (l.kind == 3) continue;
            if (l.kind == 0) for (size_t c = 0; c < 3; ++c) sum[c] += l.colour[c];
            else if (l.kind <= 2) {
                double to[3], length = 0, cosine = 0;
                for (size_t c = 0; c < 3; ++c) { to[c] = double(l.position[c]) - at.position[c]; length += to[c] * to[c]; }
                for (size_t c = 0; c < 3; ++c) cosine += at.n[c] * to[c] / std::sqrt(length);
                for (size_t c = 0; c < 3; ++c) sum[c] += l.colour[c] * std::clamp(cosine, 0.0, 1.0);
            } else for (size_t c = 0; c < 4; ++c) sum[c] += kernel[k & 3][c];
            if (sum[0] > 8) break;
        }
    }

    void read_textures(std::array<double, 4>& sum) const {
        const auto add = [&](const Vec4& v) { for (size_t c = 0; c < 4; ++c) sum[c] += v[c]; };
        SampleRequest r = layer(with_changes(), 2);                    // layers.SampleBias
        r.bias = p.b[0];
        r.offset = {1, -2, 0};
        add(picture(1, 0, r));
        r = {};                                                        // sky.SampleGrad
        r.dimension = 3;
        r.has_gradient = true;
        for (size_t c = 0; c < 3; ++c) { r.at[c] = at.n[c]; r.dx[c] = quad[1].n[c] - quad[0].n[c]; r.dy[c] = quad[2].n[c] - quad[0].n[c]; }
        add(picture(3, 0, r));
        r = texel(2, float(p.i[0]), float(p.i[1]), float(p.i[2]));     // volume.Load
        r.has_lod = true;
        add(picture(4, 0, r));

        r = with_changes();                                            // shadow.SampleCmp
        r.compare = true;
        r.reference = p.a[2];
        sum[3] += picture(2, 1, r)[0];
        r = here();                                                    // shadow.SampleCmpLevelZero
        r.compare = r.has_lod = true;
        r.reference = p.a[3];
        r.offset = {3, 1, 0};
        sum[3] += picture(2, 1, r)[0];
        r = here();                                                    // shadow.GatherCmp
        r.compare = r.gather = true;
        r.reference = p.a[0];
        for (const float v : picture(2, 1, r)) sum[3] += 0.25 * v;

        r = layer(here(), 0);                                          // layers.GatherGreen
        r.gather = true;
        r.component = 1;
        add(picture(1, 0, r));
        r = texel(1, std::trunc(at.position[0]), std::trunc(at.position[1]), 0);       // samples.Load
        r.sample = 1;
        add(picture(5, 0, r));
        for (size_t c = 0; c < 4; ++c) sum[c] += double(p.i[3]) + double(c);           // typed.Load: see typed_texel
    }

    uint32_t mixed_bits() const {
        const uint32_t y = p.u[1], w = p.u[3];
        uint32_t reversed = 0;
        for (uint32_t b = 0; b < 32; ++b) reversed |= (w >> b & 1) << (31 - b);
        return (uint32_t(std::popcount(y)) << (p.u[2] & 7)) ^ reversed ^ uint32_t(31 - std::countl_zero(y)) ^ uint32_t(std::countr_zero(w)) ^ (y / std::max(p.u[2], 1u)) ^ (y % 7);
    }

    Result shade(bool front) const {
        std::array<double, 4> sum{};
        light_up(sum);
        read_textures(sum);
        Result r;
        for (size_t c = 0; c < 4; ++c) {
            const double a = p.a[c], b = p.b[c];
            r.colour.push_back(front ? sum[c] * at.np[c]
                : sum[c] - std::floor(sum[c]) + std::sin(a) * std::cos(b) + std::sqrt(std::fabs(a)) + std::exp2(b) - std::log2(std::fabs(a) + 1) + 1 / std::sqrt(std::fabs(b) + 1) + std::nearbyint(a)
                    + std::floor(b) + std::ceil(a) + std::trunc(b));
        }
        const uint32_t width = kLayers.width >> 1, height = kLayers.height >> 1;       // of level 1
        r.id = {mixed_bits() + kRaw[1], width * height + kLayers.levels + kLayers.layers, uint32_t(std::max(p.i[0] * p.i[1], p.i[2]) >> 2), 0x3800u | 5u << 16};     // 0.5 as a half; 0x4512 is 5.07
        double x = 0, y = 0;
        for (size_t c = 0; c < 2; ++c) {
            x += std::pow((double(quad[1].uv[c]) - quad[0].uv[c]) * kShadow.width, 2);
            y += std::pow((double(quad[2].uv[c]) - quad[0].uv[c]) * kShadow.width, 2);
        }
        r.depth = double(at.position[2]) * at.position[3] + std::log2(std::sqrt(std::max(x, y)));
        return r;
    }
};

Bits4 typed_texel(const SampleRequest& r) {                            // of a Buffer<uint4>
    CHECK(r.fetch && r.dimension == 5);
    const uint32_t x = uint32_t(r.at[0]);
    return words(x, x + 1, x + 2, x + 3);
}

void provide(Invocation& io, const Translated& s, const Pixel& p, const std::vector<Light>& lights, bool front) {
    io.buffers[s.constants(0)] = bytes_of(std::vector<Parameters>{kParameters});
    io.buffers[s.binding(Slot::StorageRead, 7)] = bytes_of(lights);
    io.buffers[s.binding(Slot::StorageRead, 8)] = bytes_of(Words(std::begin(kRaw), std::end(kRaw)));
    io.images[s.binding(Slot::Texture, 1)] = kLayers;
    io.images[s.binding(Slot::Texture, 2)] = kShadow;
    io.builtins[BiFragCoord] = floats(p.position[0], p.position[1], p.position[2], 1 / p.position[3]);
    io.builtins[BiFrontFacing] = words(front ? 1 : 0);
    put(io, s, "NORMAL", 0, float_words({p.n.begin(), p.n.end()}));
    put(io, s, "TEXCOORD", 0, float_words({p.uv.begin(), p.uv.end()}));
    put(io, s, "TEXCOORD", 3, float_words({p.np.begin(), p.np.end()}));
    show_pictures(io, s);
    io.sample_integers = typed_texel;
}

}  // namespace

void check_stress_pixels(std::span<const unsigned char> container) {
    const Translated s = translate(container);
    std::array<Pixel, 4> pixels;
    for (size_t i = 0; i < 4; ++i) {
        const float x = float(i & 1), y = float(i >> 1);
        pixels[i] = {{10.5f + x, 20.5f + y, 0.25f, 2}, {0.125f + 0.25f * x, 0.25f - 0.125f * y, 0.875f}, {0.25f + 0.0625f * x, 0.5f + 0.03125f * y}, {1, 0.5f + 0.25f * x, 2, 0.75f - 0.25f * y}};
    }
    // One of each kind; then a first one so bright that the loop ends with it.
    const std::vector<Light> usual = {{{0, 0, 0, 0}, {0.5f, 0.25f, 0.125f}, 0}, {{20, 30, 40, 0}, {1, 0.5f, 0.25f}, 1}, {{0, 0, 0, 0}, {100, 100, 100}, 3},
                                      {{0, 0, 0, 0}, {50, 50, 50}, 7}, {{12, 18, 5, 0}, {0.25f, 0.75f, 1}, 2}};
    std::vector<Light> bright = usual;
    bright[0].colour[0] = 9;
    for (const std::vector<Light>& lights : {usual, bright})
        for (const bool front : {true, false}) {
            std::array<Invocation, 4> quad;
            for (size_t i = 0; i < 4; ++i) provide(quad[i], s, pixels[i], lights, front);
            CHECK(run_four(s, quad));
            for (size_t i = 0; i < 4; ++i) {
                const Result wanted = Reference{kParameters, lights, pixels, pixels[i]}.shade(front);
                const std::string what = "pixel " + std::to_string(i);
                CHECK(nothing_undefined(quad[i]) && !quad[i].discarded);
                CHECK(close_to(what + ", SV_Target0", wanted.colour, quad[i].outputs[0]));
                CHECK(same({'u', {wanted.id.begin(), wanted.id.end()}}, quad[i].outputs[1], what + ", SV_Target1"));
                CHECK_NEAR(quad[i].depth, wanted.depth, 1e-5);
            }
        }
}

void check_stress_vertices(std::span<const unsigned char> container) {
    const Translated s = translate(container);
    for (uint32_t id = 0; id < 3; ++id) {
        Invocation io;
        io.builtins[BiVertexIndex] = words(id);
        CHECK(run(s.result.spirv, io) && nothing_undefined(io));
        const double x = id == 1 ? 3 : -1, y = id == 2 ? 3 : -1, w = 1 + 0.25 * id, length = std::sqrt(x * x + y * y + 2.25);
        const Bits4 at = floats(io.position[0], io.position[1], io.position[2], io.position[3]);
        CHECK(close_to("SV_Position", {x * w, y * w, 0.5 * w, w}, at));
        CHECK(close_to("NORMAL", {x / length, y / length, 1.5 / length}, taken(io, s, "NORMAL", 0)));
        CHECK(close_to("TEXCOORD0", {x * 0.5 + 0.5, y * 0.5 + 0.5}, taken(io, s, "TEXCOORD", 0)));
        CHECK(close_to("TEXCOORD3", {x, y, double(id), 1}, taken(io, s, "TEXCOORD", 3)));
    }
}
