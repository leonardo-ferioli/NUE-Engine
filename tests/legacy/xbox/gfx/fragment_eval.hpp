// Fragments for the tests: a state set up as the console's Direct3D would, the shader that the module writes for it, run on the CPU with textures that are functions; and
// the register combiners once more in plain C++, straight from the chip's words, for the comparison.
#pragma once
#include "nue_test.h"
#include "spirv_eval.hpp"

#include "interface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <random>
#include <string>

namespace xbox_test {

namespace gfx = nue::legacy::xbox::gfx;
using Vec4 = std::array<float, 4>;

inline void set(gfx::KelvinState& s, uint32_t method, uint32_t value) { s.registers[method / 4] = value; }
inline void setf(gfx::KelvinState& s, uint32_t method, float value) { std::memcpy(&s.registers[method / 4], &value, 4); }

// ---- words of the combiners
inline constexpr uint32_t Zero = 0, C0 = 1, C1 = 2, Fog = 3, Diffuse = 4, Specular = 5, T0 = 8, T1 = 9, T2 = 10, T3 = 11, R0 = 12, R1 = 13, SumOfTwo = 14, Product = 15;
inline constexpr uint32_t Alpha = 0x10, Invert = 1u << 5, Expand = 2u << 5, ExpandNegated = 3u << 5, Half = 4u << 5, HalfNegated = 5u << 5, Signed = 6u << 5, SignedNegated = 7u << 5, One = Zero | Invert;
constexpr uint32_t words(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 24 | b << 16 | c << 8 | d; }
inline constexpr uint32_t DotCD = 1u << 12, DotAB = 1u << 13, Mux = 1u << 14, Less = 1u << 15, Twice = 2u << 15, LessTwice = 3u << 15, FourTimes = 4u << 15, Halved = 6u << 15, BlueCD = 1u << 18, BlueAB = 1u << 19;
constexpr uint32_t to(uint32_t ab, uint32_t cd, uint32_t sum, uint32_t rest = 0) { return cd | ab << 4 | sum << 8 | rest; }

struct Fragment {
    bool drawn = false;
    Vec4 color{};
    float depth = 0;
};

struct Scene {
    using Texture = std::function<Vec4(const Vec4& at, float lod)>;

    gfx::KelvinState s;
    gfx::TargetSize target{640, 480};
    std::map<uint32_t, Vec4> inputs;                                // by location: 0 to 3 colours, 4 fog, 5 to 8 coordinates
    std::array<Texture, 4> texture;
    bool front = true;
    float w = 1;
    std::array<Vec4, 4> seen{};                                     // where each texture was read last
    std::array<uint32_t, 4> reads{};
    std::string name;                                               // keeps the shader for spirv-val

    Scene() {
        for (uint32_t n = 0; n < 4; ++n) {
            set(s, gfx::kTextureFormat + 0x40 * n, 6u << 8 | 2u << 4 | 8u | 1u << 16 | 8u << 20 | 8u << 24);                   // A8R8G8B8, 256 x 256, no border texels
            set(s, gfx::kTextureFilter + 0x40 * n, 1u << 16 | 1u << 24);                                                          // nearest
        }
        // What texture stage 0 or the vertices give goes to the picture when nobody says more: nothing, spare 0
        set(s, gfx::kCombinerControl, 1);
    }

    void stage(uint32_t n, uint32_t program) {
        const uint32_t shift = 5 * n;
        set(s, gfx::kStagePrograms, (s.get(gfx::kStagePrograms) & ~(31u << shift)) | program << shift);
        set(s, gfx::kTextureControl0 + 0x40 * n, s.texture(n, gfx::kTextureControl0) | 1u << 30);
    }
    void coordinates(uint32_t n, Vec4 v) { inputs[5 + n] = v; }
    // A texture register that holds these numbers, 0 to 1.
    void constant_stage(uint32_t n, Vec4 v) { stage(n, 4); coordinates(n, v); }
    void format(uint32_t n, uint32_t number) { set(s, gfx::kTextureFormat + 0x40 * n, (s.texture(n, gfx::kTextureFormat) & ~0xFF00u) | number << 8); }
    void set_stage(uint32_t n, uint32_t method, uint32_t value) { set(s, method + 0x40 * n, value); }

    void combiner(uint32_t n, uint32_t color_in, uint32_t color_out, uint32_t alpha_in, uint32_t alpha_out) {
        set(s, gfx::kCombinerColorIn + 4 * n, color_in);
        set(s, gfx::kCombinerColorOut + 4 * n, color_out);
        set(s, gfx::kCombinerAlphaIn + 4 * n, alpha_in);
        set(s, gfx::kCombinerAlphaOut + 4 * n, alpha_out);
        set(s, gfx::kCombinerControl, (s.get(gfx::kCombinerControl) & ~0xFFu) | std::max(s.get(gfx::kCombinerControl) & 0xFFu, n + 1));
    }
    // The register as it is, through the final combiner: 0 to 1 of it.
    void show(uint32_t reg) {
        set(s, gfx::kFinalCombiner0, words(Zero, Zero, Zero, reg));
        set(s, gfx::kFinalCombiner1, (reg | Alpha) << 8);
    }

    nue::d3d11x::TranslatedShader shader() const { return gfx::fragment_shader(gfx::fragment_key(s)); }

    Fragment run() {
        const nue::d3d11x::TranslatedShader made = shader();
        if (!name.empty()) keep_shader("fragment_" + name, made.spirv);
        SpirvEval e(made.spirv);
        gfx::Constants constants;
        gfx::fragment_constants(s, target, constants);
        e.constants = constants;
        e.inputs = inputs;
        e.front_facing = front;
        e.frag_coord = {0.5f, 0.5f, 0, 1.0f / w};
        reads = {};
        e.sample = [&](uint32_t binding, const Vec4& at, float lod) {
            for (const auto& b : made.bindings) {
                if (b.kind != nue::d3d11x::BindingKind::Texture || b.binding != binding) continue;
                seen[b.slot] = at;
                ++reads[b.slot];
                if (texture[b.slot]) return texture[b.slot](at, lod);
            }
            return Vec4{0, 0, 0, 1};
        };
        Fragment f;
        f.drawn = e.run();
        CHECK_STR(e.error.c_str(), "");
        if (f.drawn) f.color = e.outputs[0];
        f.depth = e.depth;
        return f;
    }
};

inline Vec4 bytes(uint32_t argb) { return {float(argb >> 16 & 0xFF) / 255, float(argb >> 8 & 0xFF) / 255, float(argb & 0xFF) / 255, float(argb >> 24) / 255}; }
inline Scene::Texture solid(uint32_t argb) { return [argb](const Vec4&, float) { return bytes(argb); }; }

inline void check_color(const Fragment& f, Vec4 expected, float within = 1e-4f) {
    CHECK(f.drawn);
    for (unsigned c = 0; c < 4; ++c) CHECK_NEAR(f.color[c], expected[c], within);
}

// ---- the combiners by themselves

struct CombinerInputs { Vec4 diffuse{}, specular{}, fog{}; std::array<Vec4, 4> texture{}; bool stage0 = true; };
struct CombinerTrace {
    Vec4 color{};
    bool close_call = false;                                        // a selection by a bit of spare 0's alpha that the last digit of a float decides
    bool truncation_matters = false;                                // that byte is another one without rounding
    bool negative_part = false;                                     // a part of the final sum is below 0, and something reads the sum
    bool shared_register = false;                                   // two results of a stage name one register
};

class CombinerChip {
public:
    CombinerChip(const gfx::KelvinState& state, const CombinerInputs& in) : s(state) {
        r[Fog] = in.fog;
        r[Diffuse] = in.diffuse;
        r[Specular] = in.specular;
        for (unsigned n = 0; n < 4; ++n) r[T0 + n] = in.texture[n];
        r[R0][3] = in.stage0 ? in.texture[0][3] : 1.0f;
    }

    CombinerTrace run() {
        const uint32_t control = s.get(gfx::kCombinerControl);
        for (uint32_t n = 0; n < std::min(control & 0xFF, 8u); ++n) {
            r[C0] = bytes(s.get(gfx::kCombinerConstant0 + (control >> 12 & 1 ? 4 * n : 0)));
            r[C1] = bytes(s.get(gfx::kCombinerConstant1 + (control >> 16 & 1 ? 4 * n : 0)));
            stage(n, control >> 8 & 1);
        }
        const uint32_t w0 = s.get(gfx::kFinalCombiner0), w1 = s.get(gfx::kFinalCombiner1);
        if (w0 | w1) last(w0, w1);
        else trace.color = r[R0];
        for (float& c : trace.color) c = std::clamp(c, 0.0f, 1.0f);
        return trace;
    }

private:
    const gfx::KelvinState& s;
    std::array<Vec4, 16> r{};
    CombinerTrace trace;

    static float map(float x, uint32_t operand) {
        const float p = std::max(x, 0.0f);
        const float results[8] = {p, 1 - std::min(p, 1.0f), 2 * p - 1, 1 - 2 * p, p - 0.5f, 0.5f - p, x, -x};
        return results[operand >> 5 & 7];
    }
    // Component 0 to 2 for the colours, 3 for alpha.
    float operand(uint32_t word, unsigned which, unsigned component) const {
        const uint32_t o = word >> (24 - 8 * which) & 0xFF;
        const Vec4& v = r[o & 15];
        return map(o & 16 ? v[3] : component == 3 ? v[2] : v[component], o);
    }
    static float end(float x, uint32_t out) {
        static constexpr float scales[4] = {1, 2, 4, 0.5f};
        if (out >> 15 & 1) x -= 0.5f;
        return std::clamp(x * scales[out >> 16 & 3], -1.0f, 1.0f);
    }

    void stage(uint32_t n, bool high) {
        const uint32_t in = s.get(gfx::kCombinerColorIn + 4 * n), out = s.get(gfx::kCombinerColorOut + 4 * n);
        const uint32_t alpha_in = s.get(gfx::kCombinerAlphaIn + 4 * n), alpha_out = s.get(gfx::kCombinerAlphaOut + 4 * n);
        const float select = r[R0][3], scaled = select * 255;
        const bool second = high ? select >= 0.5f : std::fmod(std::fabs(std::floor(scaled + 0.5f)), 2.0f) == 1;
        if ((out | alpha_out) & Mux) {
            const float past_half = scaled + 0.5f - std::floor(scaled + 0.5f);
            trace.close_call |= high ? std::fabs(select - 0.5f) < 1e-4f : past_half < 1e-2f || past_half > 0.99f;
            trace.truncation_matters |= !high && int(scaled) != int(std::floor(scaled + 0.5f));
        }
        float ab[4], cd[4], sum[4];
        for (unsigned c = 0; c < 4; ++c) {
            const uint32_t word = c == 3 ? alpha_in : in, results = c == 3 ? alpha_out : out;
            float first = operand(word, 0, c) * operand(word, 1, c), other = operand(word, 2, c) * operand(word, 3, c);
            if (c < 3 && out & DotAB) { first = 0; for (unsigned i = 0; i < 3; ++i) first += operand(in, 0, i) * operand(in, 1, i); }
            if (c < 3 && out & DotCD) { other = 0; for (unsigned i = 0; i < 3; ++i) other += operand(in, 2, i) * operand(in, 3, i); }
            ab[c] = end(first, results);
            cd[c] = end(other, results);
            sum[c] = end(results & Mux ? (second ? other : first) : first + other, results);
        }
        for (unsigned c = 0; c < 4; ++c) {
            const uint32_t results = c == 3 ? alpha_out : out, to_cd = results & 15, to_ab = results >> 4 & 15, to_sum = results >> 8 & 15;
            put(to_sum, c, sum[c]);
            put(to_ab, c, ab[c]);
            put(to_cd, c, cd[c]);
            if (to_ab && to_ab == to_sum) { put(to_ab, c, cd[c]); trace.shared_register = true; }
            if (to_cd && (to_cd == to_ab || to_cd == to_sum)) trace.shared_register = true;
            if (c == 2 && out & BlueAB && to_ab) put(to_ab, 3, to_ab == to_cd || to_ab == to_sum ? cd[2] : ab[2]);
            if (c == 2 && out & BlueCD && to_cd) put(to_cd, 3, cd[2]);
        }
    }
    void put(uint32_t reg, unsigned component, float v) { if (reg == Diffuse || reg == Specular || (reg >= T0 && reg <= R1)) r[reg][component] = v; }

    void last(uint32_t w0, uint32_t w1) {
        r[C0] = bytes(s.get(gfx::kFinalConstant0));
        r[C1] = bytes(s.get(gfx::kFinalConstant1));
        r[SumOfTwo] = r[Product] = {};
        bool sum_is_read = false;
        for (unsigned n = 0; n < 4; ++n) sum_is_read |= (w0 >> 8 * n & 15) == SumOfTwo || (n && (w1 >> 8 * n & 15) == SumOfTwo);
        for (unsigned c = 0; c < 3; ++c) {
            float specular = std::max(r[Specular][c], 0.0f), spare = std::max(r[R0][c], 0.0f);
            trace.negative_part |= sum_is_read && (r[Specular][c] < 0 || r[R0][c] < 0);
            if (w1 & 0x40) specular = 1 - specular;
            if (w1 & 0x20) spare = 1 - spare;
            r[SumOfTwo][c] = w1 & 0x80 ? std::min(specular + spare, 1.0f) : specular + spare;
        }
        Vec4 product{};
        for (unsigned c = 0; c < 3; ++c) product[c] = operand(w1, 0, c) * operand(w1, 1, c);
        r[Product] = product;
        for (unsigned c = 0; c < 3; ++c) {
            const float a = operand(w0, 0, c);
            trace.color[c] = operand(w0, 3, c) + a * operand(w0, 1, c) + (1 - a) * operand(w0, 2, c);
        }
        trace.color[3] = operand(w1, 2, 3);
    }
};

// ---- random states
class Random {
public:
    explicit Random(uint32_t seed) : engine_(seed) {}
    uint32_t below(uint32_t n) { return uint32_t(engine_() % n); }
    uint32_t word() { return uint32_t(engine_()); }
    float number(float low, float high) { return low + (high - low) * float(engine_() >> 8) / 16777216.0f; }
    Vec4 color() { return {number(0, 1), number(0, 1), number(0, 1), number(0, 1)}; }
    template <size_t N> uint32_t of(const std::array<uint32_t, N>& list) { return list[below(N)]; }

private:
    std::mt19937 engine_;
};

// One to eight combiner stages and a final one with any words that mean something, over four texture registers, two colours and fog.
struct RandomCombiners {
    Scene scene;
    CombinerInputs in;

    // `apart`: the results of a stage go to different registers.
    RandomCombiners(Random& random, uint32_t stages, bool apart = false) {
        static constexpr std::array<uint32_t, 12> kRead{Zero, C0, C1, Fog, Diffuse, Specular, T0, T1, T2, T3, R0, R1};
        static constexpr std::array<uint32_t, 12> kWrite{0, 0, Diffuse, Specular, T0, T1, T2, T3, R0, R0, R1, R1};
        static constexpr std::array<uint32_t, 8> kOps{0, 0, Less, Twice, LessTwice, FourTimes, Halved, 0};
        const auto operand = [&] { return random.of(kRead) | random.below(16) << 4; };
        const auto four = [&] { const uint32_t a = operand(), b = operand(), c = operand(), d = operand(); return words(a, b, c, d); };
        const auto results = [&] {
            uint32_t ab = random.of(kWrite), cd = random.of(kWrite), sum = random.of(kWrite);
            while (apart && ab && ab == cd) cd = random.of(kWrite);
            while (apart && sum && (sum == ab || sum == cd)) sum = random.of(kWrite);
            return to(ab, cd, sum, random.of(kOps));
        };
        gfx::KelvinState& s = scene.s;
        for (uint32_t n = 0; n < stages; ++n) {
            const uint32_t color_in = four(), alpha_in = four();
            const uint32_t color_out = results() | (random.word() & (DotCD | DotAB | Mux | BlueCD | BlueAB)), alpha_out = results() | (random.word() & Mux);
            scene.combiner(n, color_in, color_out, alpha_in, alpha_out);
            set(s, gfx::kCombinerConstant0 + 4 * n, random.word());
            set(s, gfx::kCombinerConstant1 + 4 * n, random.word());
        }
        set(s, gfx::kCombinerControl, stages | (random.word() & 0x11100));
        if (random.below(4)) {
            const auto last = [&](uint32_t most) { const uint32_t reg = random.below(6) ? random.of(kRead) : R1 + 1 + random.below(most); return reg | random.below(16) << 4; };
            const uint32_t a = last(2), b = last(2), c = last(2), d = last(2), e = last(1), f = last(1), g = last(2);
            set(s, gfx::kFinalCombiner0, words(a, b, c, d));
            set(s, gfx::kFinalCombiner1, words(e, f, g, random.below(8) << 5));
        }
        set(s, gfx::kFinalConstant0, random.word());
        set(s, gfx::kFinalConstant1, random.word());
        const uint32_t fog = random.word();
        set(s, gfx::kFogColor, fog);

        in.diffuse = random.color();
        in.specular = random.color();
        const Vec4 fog_argb = bytes(fog);
        in.fog = {fog_argb[2], fog_argb[1], fog_argb[0], random.number(0, 1)};                                                    // red is the lowest byte
        in.stage0 = random.below(4) != 0;
        for (uint32_t n = 0; n < 4; ++n) {
            in.texture[n] = random.color();
            if (n || in.stage0) scene.constant_stage(n, in.texture[n]);
            else in.texture[n] = {0, 0, 0, 1};
        }
        scene.inputs[0] = in.diffuse;
        scene.inputs[1] = in.specular;
        scene.inputs[4] = {in.fog[3], 0, 0, 1};
    }
};

}  // namespace xbox_test
