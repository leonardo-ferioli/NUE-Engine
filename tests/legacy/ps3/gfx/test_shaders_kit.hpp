// What the tests of the shaders share: a program is assembled, found in its memory, translated, loaded by the evaluator and run; whatever goes wrong on the way fails the
// test and prints the program.
#pragma once
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "nue_legacy/spirv_kit/disassemble.hpp"
#include "nue_legacy/spirv_kit/evaluate.hpp"
#include "nue_legacy/spirv_kit/module.hpp"

#include "nue_test.h"
#include "rsx_asm.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

namespace shaders_kit {
using namespace nue::legacy::ps3::rsx;
using nue::d3d11x::BindingKind;
using nue::d3d11x::TranslatedShader;
using nue::legacy::spirv::Bits4;
using nue::legacy::spirv::Evaluator;
using nue::legacy::spirv::Invocation;
using nue::legacy::spirv::SampleRequest;
using nue::legacy::spirv::Vec4;

inline constexpr float kInfinity = std::numeric_limits<float>::infinity(), kNaN = std::numeric_limits<float>::quiet_NaN();

inline uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }
inline Bits4 bits(const Vec4& v) { return {bits(v[0]), bits(v[1]), bits(v[2]), bits(v[3])}; }
inline Vec4 floats(const Bits4& b) { return {std::bit_cast<float>(b[0]), std::bit_cast<float>(b[1]), std::bit_cast<float>(b[2]), std::bit_cast<float>(b[3])}; }

inline bool same(float a, float b, float eps) {
    if (std::isnan(a) || std::isnan(b)) return std::isnan(a) && std::isnan(b);
    if (std::isinf(a) || std::isinf(b)) return a == b;
    return std::fabs(a - b) <= eps * std::max(1.0f, std::fabs(b));
}
inline bool alike(const char* file, int line, const Vec4& got, const Vec4& want, float eps, const std::string& what) {
    ++nue_test::checks();
    if (same(got[0], want[0], eps) && same(got[1], want[1], eps) && same(got[2], want[2], eps) && same(got[3], want[3], eps)) return true;
    ++nue_test::failures();
    std::printf("  FAIL %s:%d: %s: (%g, %g, %g, %g), expected (%g, %g, %g, %g)\n", file, line, what.c_str(), double(got[0]), double(got[1]), double(got[2]), double(got[3]), double(want[0]),
        double(want[1]), double(want[2]), double(want[3]));
    return false;
}
// CHECK_STR for a text that is made in its place: it lives until both were compared.
#define CHECK_TEXT(got, want) do { const std::string text_ = (got); CHECK_STR(text_.c_str(), want); } while (0)
#define CHECK_VEC(got, ...) shaders_kit::alike(__FILE__, __LINE__, (got), shaders_kit::Vec4 __VA_ARGS__, 1e-5f, #got)
#define CHECK_VEC_OF(what, got, want) shaders_kit::alike(__FILE__, __LINE__, (got), (want), 1e-5f, (what))

inline bool failed(const std::string& what, const std::string& text) {
    ++nue_test::checks();
    ++nue_test::failures();
    std::printf("  FAIL %s\n%s\n", what.c_str(), text.c_str());
    return false;
}

inline uint32_t binding_of(const TranslatedShader& shader, BindingKind kind, uint32_t slot) {
    for (const auto& b : shader.bindings) if (b.kind == kind && b.slot == slot) return b.binding;
    return 0xffffffff;
}
inline std::vector<std::byte> bytes_of(const void* data, size_t size) {
    std::vector<std::byte> b(size);
    std::memcpy(b.data(), data, size);
    return b;
}

// A vertex program and everything around it. Attributes come from the uniforms unless key.inputs names them.
struct VertexRun {
    VertexKey key;
    VertexUniforms uniforms;
    Invocation in;
    TranslatedShader shader;
    Vec4 position{};

    VertexRun() { key.output_mask = 0x3FF03F; }                      // colours, fog, point size, every coordinate; no planes
    void constant(uint32_t n, const Vec4& v) { std::copy(v.begin(), v.end(), uniforms.constants[n]); }
    void attribute(uint32_t n, const Vec4& v) { std::copy(v.begin(), v.end(), uniforms.attributes[n]); }

    bool translate(const rsx_asm::VertexCode& program, uint32_t base = 0) {
        std::vector<std::array<uint32_t, 4>> memory(base);
        const auto words = program.words(base);
        memory.insert(memory.end(), words.begin(), words.end());
        if (!scan_vertex_program(memory, base, key)) return failed("the vertex program has no end", disassemble_vertex(memory));
        Translated t = translate_vertex(key);
        if (!t.error.empty()) return failed(t.error, disassemble_vertex(memory));
        shader = std::move(t.shader);
        return true;
    }
    bool run() {
        std::string error;
        Evaluator evaluator;
        if (!evaluator.load(shader.spirv, &error)) return failed(error, nue::legacy::spirv::disassemble(shader.spirv) + disassemble_vertex(key.program));
        if (const uint32_t b = binding_of(shader, BindingKind::ConstantBuffer, 0); b != 0xffffffff) in.buffers[b] = bytes_of(&uniforms, sizeof uniforms);
        if (!evaluator.run(in, &error)) return failed(error, nue::legacy::spirv::disassemble(shader.spirv) + disassemble_vertex(key.program));
        position = in.position;
        return true;
    }
    bool run(const rsx_asm::VertexCode& program) { return translate(program) && run(); }
    Vec4 at(uint32_t location) const { const auto it = in.outputs.find(location); return it == in.outputs.end() ? Vec4{kNaN, kNaN, kNaN, kNaN} : floats(it->second); }
    Vec4 tex(uint32_t n) const { return at(kVaryingCoordinate + n); }
};

// A fragment program, for one pixel or for four.
struct FragmentRun {
    FragmentKey key;
    FragmentUniforms uniforms;
    FragmentSource source;
    std::vector<uint8_t> memory;
    std::array<Invocation, 4> quad;
    TranslatedShader shader;
    Invocation& in = quad[0];

    FragmentRun() { key.control = 0x40; for (Invocation& p : quad) p.builtins[nue::legacy::spirv::BiFragCoord] = bits(Vec4{0.5f, 0.5f, 0.25f, 1}); }       // r0 is the colour
    FragmentRun(const FragmentRun&) = delete;
    void input(uint32_t location, const Vec4& v) { for (Invocation& p : quad) p.inputs[location] = bits(v); }
    void tex(uint32_t n, const Vec4& v) { input(kVaryingCoordinate + n, v); }

    bool translate(const rsx_asm::FragmentCode& program) {
        memory = program.bytes();
        if (!scan_fragment_program(memory, source, key.program)) return failed("the fragment program has no end", disassemble_fragment(memory));
        Translated t = translate_fragment(key, source);
        if (!t.error.empty()) return failed(t.error, disassemble_fragment(memory));
        shader = std::move(t.shader);
        return true;
    }
    bool run(bool four = false) {
        std::string error;
        Evaluator evaluator;
        const auto text = [&] { return nue::legacy::spirv::disassemble(shader.spirv) + disassemble_fragment(memory); };
        if (!evaluator.load(shader.spirv, &error)) return failed(error, text());
        std::vector<std::byte> buffer = bytes_of(&uniforms, sizeof uniforms);
        buffer.resize(sizeof uniforms + source.constant_offsets.size() * 16);
        read_fragment_constants(memory, source, std::span(buffer).subspan(sizeof uniforms));
        const uint32_t b = binding_of(shader, BindingKind::ConstantBuffer, 0);
        if (b != 0xffffffff) for (Invocation& p : quad) p.buffers[b] = buffer;
        if (!(four ? evaluator.run_quad(quad, &error) : evaluator.run(in, &error))) return failed(error, text());
        return true;
    }
    bool run(const rsx_asm::FragmentCode& program, bool four = false) { return translate(program) && run(four); }
    Vec4 color(uint32_t n = 0, uint32_t pixel = 0) const {
        const auto it = quad[pixel].outputs.find(n);
        return it == quad[pixel].outputs.end() ? Vec4{kNaN, kNaN, kNaN, kNaN} : floats(it->second);
    }
    void sampler(const std::function<Vec4(const SampleRequest&)>& f) { for (Invocation& p : quad) p.sample = f; }
};

// What one operation of each kind makes of its sources: the result comes out as it stands in a whole register.
inline Vec4 vertex_op(const std::function<void(rsx_asm::VertexCode&)>& write, const std::vector<Vec4>& attributes) {
    VertexRun r;
    for (uint32_t i = 0; i < attributes.size(); ++i) r.attribute(i, attributes[i]);
    rsx_asm::VertexCode p;
    write(p);
    p.end();
    return r.run(p) ? r.tex(0) : Vec4{kNaN, kNaN, kNaN, kNaN};
}

}  // namespace shaders_kit
