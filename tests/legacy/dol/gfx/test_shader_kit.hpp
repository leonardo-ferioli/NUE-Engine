// What the tests of the shaders share: random registers, a shader made of a state and run on the CPU by the SPIR-V kit's evaluator, and the parts of a module that a
// renderer looks at.
#pragma once
#include "nue_legacy/dol/gfx/shader.hpp"
#include "nue_legacy/dol/gfx/vertex.hpp"
#include "nue_legacy/spirv_kit/disassemble.hpp"
#include "nue_legacy/spirv_kit/evaluate.hpp"
#include "nue_legacy/spirv_kit/module.hpp"

#include "nue_test.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace kit {
using namespace nue::legacy::dol::gx;
using nue::d3d11x::BindingKind;
using nue::d3d11x::TranslatedShader;
using nue::legacy::spirv::Bits4;
using nue::legacy::spirv::Evaluator;
using nue::legacy::spirv::Invocation;
using nue::legacy::spirv::SampleRequest;
using nue::legacy::spirv::Vec4;

inline uint32_t bits_of(float v) { return std::bit_cast<uint32_t>(v); }
inline float number(uint32_t b) { return std::bit_cast<float>(b); }
inline Vec4 numbers(const Bits4& b) { return {number(b[0]), number(b[1]), number(b[2]), number(b[3])}; }

// The same numbers everywhere. What they are used for is not: compilers work out the arguments of a call in different orders (clang for Windows from the last one), so the
// random states of a test differ between systems.
struct Random {
    uint64_t state;
    explicit Random(uint64_t seed) : state(seed * 0x9E3779B97F4A7C15ull + 1) {}
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return uint32_t(state >> 24);
    }
    uint32_t below(uint32_t n) { return uint32_t(uint64_t(next()) * n >> 32); }
    bool chance(uint32_t percent) { return below(100) < percent; }
    float real(float low, float high) { return low + (high - low) * (float(next() >> 8) / 16777216.0f); }
    // As people write numbers: often a whole one, a half, or 0
    float plain(float limit) { return chance(30) ? float(int(below(5)) - 2) * 0.5f : real(-limit, limit); }
};

inline void put(uint32_t& reg, uint32_t at, uint32_t count, uint32_t value) {
    const uint32_t mask = ((1u << count) - 1) << at;
    reg = (reg & ~mask) | (value << at & mask);
}
inline uint32_t& xf(State& s, uint32_t address) { return s.xf[address - 0x1000]; }

template <class T> std::vector<std::byte> bytes_of(const T& v) {
    std::vector<std::byte> out(sizeof v);
    std::memcpy(out.data(), &v, sizeof v);
    return out;
}

// A state in which one TEV stage passes the first lit colour on, and everything else is off.
inline State plain_state() {
    State s;
    s.bp[0xC0] = 10 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19;                       // d = raster colour, a = b = c = 0, clamped
    s.bp[0xC1] = 5 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19;                    // d = raster alpha
    for (uint32_t t = 0; t < 4; ++t) s.bp[0xF6 + 2 * t] = 0 | 1 << 2, s.bp[0xF7 + 2 * t] = 2 | 3 << 2;
    s.bp[0xF3] = 7 << 16 | 7 << 19;                                                // always
    s.bp[0x59] = 171 | 171 << 10;                                                  // the 342 of every coordinate on the screen
    s.bp[0x40] = 1 | 3 << 1 | 1 << 4;                                              // depth is tested and written
    s.bp[0x41] = 1 << 3 | 1 << 4;
    xf(s, 0x1009) = 1;
    xf(s, 0x101A) = bits_of(320);
    xf(s, 0x101B) = bits_of(-240);
    xf(s, 0x101C) = xf(s, 0x101F) = bits_of(16777215);
    xf(s, 0x101D) = bits_of(320 + 342);
    xf(s, 0x101E) = bits_of(240 + 342);
    xf(s, 0x1020) = xf(s, 0x1022) = bits_of(1);
    xf(s, 0x1024) = bits_of(1);
    xf(s, 0x1026) = 1;                                                             // orthographic: the position is the picture's
    for (uint32_t i = 0; i < 3; ++i) s.position_matrices[5 * i] = s.normal_matrices[4 * i] = s.post_matrices[5 * i] = bits_of(1);
    return s;
}

// A shader and the evaluator that runs it.
struct Program {
    TranslatedShader shader;
    bool good = false;
    std::map<uint32_t, uint32_t> textures;                          // binding -> slot

    explicit Program(TranslatedShader s) : shader(std::move(s)), evaluator_(std::make_unique<Evaluator>()) {
        std::string error;
        good = evaluator_->load(shader.spirv, &error);
        if (!good) std::printf("  refused: %s\n%s", error.c_str(), nue::legacy::spirv::disassemble(shader.spirv).c_str());
        std::set<uint32_t> bindings;
        std::map<uint32_t, uint32_t> samplers;                      // slot -> binding
        for (const auto& b : shader.bindings) {
            good &= bindings.insert(b.binding).second && b.binding < shader.bindings.size();         // each its own, without gaps
            if (b.kind == BindingKind::Texture) textures[b.binding] = b.slot;
            if (b.kind == BindingKind::Sampler) samplers[b.slot] = b.binding;
        }
        good &= shader.bindings.size() == 1 + 2 * textures.size() && samplers.size() == textures.size();
        for (const auto& [binding, slot] : textures) good &= samplers.contains(slot);
    }
    bool run(Invocation& io) {
        std::string error;
        if (!evaluator_->run(io, &error)) {
            std::printf("  does not run: %s\n%s", error.c_str(), nue::legacy::spirv::disassemble(shader.spirv).c_str());
            return false;
        }
        for (const std::string& u : io.undefined) std::printf("  undefined: %s\n", u.c_str());
        return io.undefined.empty();
    }
    Evaluator& evaluator() { return *evaluator_; }

private:
    std::unique_ptr<Evaluator> evaluator_;
};

// ---- a vertex through the vertex shader
struct VertexResult { bool ok = false; Vec4 position{}, color[2]{}; std::array<Vec4, 8> coordinate{}; std::map<uint32_t, Bits4> outputs; };

inline Invocation vertex_inputs(const Vertex& v) {
    Invocation io;
    const auto three = [&](uint32_t location, const float* f) { io.inputs[location] = {bits_of(f[0]), bits_of(f[1]), bits_of(f[2]), 0}; };
    three(0, v.position);
    io.inputs[1] = {v.matrices, 0, 0, 0};
    io.inputs[2] = {v.matrices_more[0], v.matrices_more[1], 0, 0};
    three(3, v.normal);
    three(4, v.binormal);
    three(5, v.tangent);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < 4; ++i) io.inputs[6 + c][i] = bits_of(float(v.color[c][i]) / 255.0f);
    for (uint32_t t = 0; t < 8; ++t) io.inputs[8 + t] = {bits_of(v.texture[t][0]), bits_of(v.texture[t][1]), 0, 0};
    return io;
}
inline VertexResult run_vertex(Program& program, const VertexUniforms& uniforms, const Vertex& v) {
    VertexResult out;
    Invocation io = vertex_inputs(v);
    io.buffers[0] = bytes_of(uniforms);
    if (!program.good || !program.run(io)) return out;
    out.ok = true;
    out.position = io.position;
    out.outputs = io.outputs;
    for (uint32_t c = 0; c < 2; ++c) out.color[c] = numbers(io.outputs[c]);
    for (uint32_t t = 0; t < 8; ++t)
        if (const auto it = io.outputs.find(2 + t); it != io.outputs.end()) out.coordinate[t] = numbers(it->second);
    return out;
}
inline VertexResult run_vertex(const State& state, uint32_t attributes, const Vertex& v) {
    Program program(make_vertex_shader(vertex_key(state, attributes)));
    VertexUniforms uniforms;
    fill(state, uniforms);
    return run_vertex(program, uniforms, v);
}
inline Vertex random_vertex(Random& r) {
    Vertex v{};
    for (float& f : v.position) f = r.plain(20);
    const auto direction = [&](float (&d)[3]) { for (float& f : d) f = r.plain(1.5f); };
    direction(v.normal);
    direction(v.binormal);
    direction(v.tangent);
    v.matrices = r.next();
    v.matrices_more[0] = r.next();
    v.matrices_more[1] = r.next() & 63;
    for (auto& c : v.color) for (uint8_t& b : c) b = uint8_t(r.next());
    for (auto& t : v.texture) for (float& f : t) f = r.plain(4);
    return v;
}
constexpr uint32_t kEverything = kHasNormal | kHasTangents | kHasColor0 | kHasColor1 | kHasTexture0 * 255;

// ---- a pixel through the pixel shader
struct PixelInput {
    float color[2][4]{};
    float coordinate[8][3]{};
    float place[3] = {0.5f, 0.5f, 0.5f};                            // of the middle of the pixel, and its depth
};
using Bytes = std::array<int, 4>;
using TextureFunction = std::function<Bytes(uint32_t map, int s, int t)>;       // s and t in 1/128 texel

struct PixelResult { bool ok = false, gone = false; Vec4 color{}, second{}; bool has_second = false; float depth = -1; };

// Textures sizes have to be powers of two for `texture` to see the exact coordinate.
inline Invocation pixel_inputs(const Program& program, const PixelUniforms& uniforms, const PixelInput& in, const TextureFunction& texture) {
    Invocation io;
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < 4; ++i) io.inputs[c][i] = bits_of(in.color[c][i]);
    for (uint32_t t = 0; t < 8; ++t) io.inputs[2 + t] = {bits_of(in.coordinate[t][0]), bits_of(in.coordinate[t][1]), bits_of(in.coordinate[t][2]), 0};
    io.builtins[nue::legacy::spirv::BiFragCoord] = {bits_of(in.place[0]), bits_of(in.place[1]), bits_of(in.place[2]), bits_of(1.0f)};
    io.buffers[0] = bytes_of(uniforms);
    std::array<std::array<float, 2>, 8> sizes;
    for (uint32_t m = 0; m < 8; ++m) sizes[m] = {uniforms.texture_size[m][0], uniforms.texture_size[m][1]};
    io.sample = [textures = program.textures, sizes, texture](const SampleRequest& r) -> Vec4 {
        const uint32_t map = textures.at(r.texture);
        const Bytes b = texture(map, int(std::lround(double(r.at[0]) * sizes[map][0] * 128)), int(std::lround(double(r.at[1]) * sizes[map][1] * 128)));
        return {float(b[0]) / 255.0f, float(b[1]) / 255.0f, float(b[2]) / 255.0f, float(b[3]) / 255.0f};
    };
    return io;
}
inline PixelResult run_pixel(Program& program, const PixelUniforms& uniforms, const PixelInput& in, const TextureFunction& texture) {
    PixelResult out;
    Invocation io = pixel_inputs(program, uniforms, in, texture);
    if (!program.good || !program.run(io)) return out;
    out.ok = true;
    out.gone = io.discarded;
    if (!out.gone) out.color = numbers(io.outputs[0]);
    out.has_second = !io.second_outputs.empty();
    if (out.has_second) out.second = numbers(io.second_outputs[0]);
    out.depth = io.depth;
    return out;
}
inline Bytes no_texture(uint32_t, int, int) { return {}; }
inline PixelResult run_pixel(const State& state, const PixelInput& in, const TextureFunction& texture = no_texture) {
    Program program(make_pixel_shader(pixel_key(state)));
    PixelUniforms uniforms;
    fill(state, uniforms);
    return run_pixel(program, uniforms, in, texture);
}
// Texels that say where they were read: every coordinate and every texture has others.
inline Bytes scattered(uint32_t map, int s, int t) {
    uint32_t h = uint32_t(s) * 0x9E3779B1u ^ uint32_t(t) * 0x85EBCA77u ^ (map + 1) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 13;
    return {int(h & 255), int(h >> 8 & 255), int(h >> 16 & 255), int(h >> 24)};
}

// ---- what a module says about itself: the locations of its inputs or outputs, its execution modes
inline std::set<uint32_t> locations(const std::vector<uint32_t>& words, uint32_t storage) {
    using namespace nue::legacy::spirv;
    std::map<uint32_t, uint32_t> located;
    std::set<uint32_t> out;
    for (size_t i = 5; i < words.size(); i += words[i] >> 16) {
        const uint32_t op = words[i] & 0xFFFF;
        if (op == OpDecorate && words[i + 2] == DecLocation) located[words[i + 1]] = words[i + 3];
        if (op == OpVariable && words[i + 3] == storage)
            if (const auto it = located.find(words[i + 2]); it != located.end()) out.insert(it->second);
        if (words[i] >> 16 == 0) break;
    }
    return out;
}
inline bool has_mode(const std::vector<uint32_t>& words, uint32_t mode) {
    for (size_t i = 5; i < words.size() && words[i] >> 16; i += words[i] >> 16)
        if ((words[i] & 0xFFFF) == nue::legacy::spirv::OpExecutionMode && words[i + 2] == mode) return true;
    return false;
}

}  // namespace kit
