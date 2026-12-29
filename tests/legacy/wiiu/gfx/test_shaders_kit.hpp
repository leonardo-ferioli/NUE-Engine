// What the tests of the shader translator share: a program from latte_asm.hpp is translated, its module is checked by the evaluator, and it runs with inputs, constants and textures
// that the test gives.
//
//   Program p;
//   p.alu({{op(op2::ADD, x(1), r(0, 0), r(0, 1))}});
//   p.export_pixel(0, 1);
//   Machine m(pixel_key(p, 1));                       // one interpolated parameter, in R0; colours come out as whole numbers, so that every bit is seen
//   m.call.inputs[0] = floats(1, 2, 0, 0);
//   m.run();
//   CHECK_NEAR(m.number(0, 0), 3, 0);
#pragma once
#include "latte_asm.hpp"
#include "nue_legacy/spirv_kit/evaluate.hpp"
#include "nue_legacy/spirv_kit/module.hpp"
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "nue_test.h"

#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace shaders_kit {
using namespace latte_asm;
namespace latte = nue::legacy::wiiu::latte;
namespace spirv = nue::legacy::spirv;
namespace d3d11x = nue::d3d11x;
using latte::ConstantUse;
using latte::ShaderKey;
using spirv::Bits4;
using spirv::Vec4;

inline uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }
inline float number(uint32_t v) { return std::bit_cast<float>(v); }
inline Bits4 floats(float x, float y = 0, float z = 0, float w = 0) { return {bits(x), bits(y), bits(z), bits(w)}; }
inline std::vector<std::byte> bytes_of(const std::vector<uint32_t>& words) {
    std::vector<std::byte> b(words.size() * 4);
    if (!b.empty()) std::memcpy(b.data(), words.data(), b.size());
    return b;
}

// `inputs` parameters arrive in R0, R1 ... from the locations 0, 1 ..., not interpolated. All eight targets are open and hold unsigned numbers.
inline ShaderKey pixel_key(const Program& p, uint32_t inputs = 1) {
    ShaderKey k;
    k.stage = d3d11x::Stage::Pixel;
    k.code = p.words();
    k.input_control[0] = inputs;
    for (uint32_t n = 0; n < 32; ++n) {
        k.semantics[n] = n < inputs ? (n + 1) | 1u << 10 : 0;
        k.outputs[n / 4] |= (n + 1) << (n % 4 * 8);
    }
    k.output_control = 0xFFFFFFFF;
    k.targets.fill(1);
    return k;
}
inline ShaderKey vertex_key(const Program& p) {
    ShaderKey k;
    k.stage = d3d11x::Stage::Vertex;
    k.code = p.words();
    k.semantics.fill(0xFF);
    k.clip_control = 1u << 19;                         // clip space as Direct3D has it: z passes as it is
    return k;
}

struct Machine {
    latte::Translated program;
    spirv::Evaluator evaluator;
    spirv::Invocation call;
    latte::LayerConstants layer;
    std::map<uint32_t, std::vector<uint32_t>> blocks;  // uniform blocks by number, words
    std::vector<uint32_t> file;                        // uniform registers, words
    bool ready = false;

    explicit Machine(const ShaderKey& key, const d3d11x::TranslateOptions& options = {}) : program(latte::translate(key, options)) {
        CHECK_STR(program.error.c_str(), "");
        if (!program.error.empty()) { std::printf("%s", latte::disassemble(key.code).c_str()); return; }
        std::string error;
        ready = evaluator.load(program.shader.spirv, &error);
        CHECK_STR(error.c_str(), "");
        CHECK(ready);
        if (!ready) std::printf("%s", latte::disassemble(key.code).c_str());
    }
    uint32_t binding(d3d11x::BindingKind kind, uint32_t slot) const {
        for (const auto& b : program.shader.bindings) if (b.kind == kind && b.slot == slot) return b.binding;
        return 0xFFFFFFFF;
    }
    void constants(spirv::Invocation& to) const {
        for (const ConstantUse& u : program.constants) {
            std::vector<uint32_t> words;
            if (u.kind == ConstantUse::Layer) { words.resize(sizeof layer / 4); std::memcpy(words.data(), &layer, sizeof layer); }
            else if (u.kind == ConstantUse::UniformRegisters) words = file;
            else if (const auto it = blocks.find(u.index); it != blocks.end()) words = it->second;
            words.resize(u.bytes / 4);
            uint32_t at = binding(d3d11x::BindingKind::ConstantBuffer, u.slot);
            if (at == 0xFFFFFFFF) at = binding(d3d11x::BindingKind::ConstantBufferStorage, u.slot);
            to.buffers[at] = bytes_of(words);
        }
    }
    bool run() {
        if (!ready) return false;
        constants(call);
        call.outputs.clear(); call.written.clear(); call.undefined.clear(); call.builtin_outputs.clear(); call.clip_distance.clear();
        call.discarded = false; call.depth = -1;
        std::string error;
        const bool good = evaluator.run(call, &error);
        CHECK_STR(error.c_str(), "");
        CHECK(good);
        for (const std::string& u : call.undefined) std::printf("  left open by SPIR-V: %s\n", u.c_str());
        CHECK(call.undefined.empty());
        return good;
    }
    // Four pixels side by side, for what depends on the neighbours.
    bool run_quad(std::array<spirv::Invocation, 4>& quad) {
        if (!ready) return false;
        for (spirv::Invocation& i : quad) constants(i);
        std::string error;
        const bool good = evaluator.run_quad(quad, &error);
        CHECK_STR(error.c_str(), "");
        CHECK(good);
        return good;
    }
    uint32_t word(uint32_t location, uint32_t channel) const { const auto it = call.outputs.find(location); return it == call.outputs.end() ? 0xDEADBEEF : it->second[channel]; }
    float number(uint32_t location, uint32_t channel) const { return shaders_kit::number(word(location, channel)); }
};

// The vertex inputs of one vertex as a graphics card would fetch them: little-endian numbers of 8, 16 or 32 bits at the places that the input layout says.
inline void feed(const latte::Translated& program, spirv::Invocation& to, const std::map<uint32_t, std::vector<uint8_t>>& vertex) {
    static const std::map<uint32_t, std::array<uint32_t, 2>> kFormats = {{62, {1, 1}}, {50, {1, 2}}, {30, {1, 4}}, {57, {2, 1}}, {36, {2, 2}}, {12, {2, 4}}, {42, {4, 1}}, {17, {4, 2}}, {7, {4, 3}}, {3, {4, 4}}};
    for (const d3d11x::Attribute& a : program.attributes) {
        const auto format = kFormats.find(uint32_t(a.format));
        CHECK(format != kFormats.end());
        if (format == kFormats.end()) continue;
        const auto [bytes, count] = format->second;
        CHECK_EQ(a.offset % bytes, 0u);
        const std::vector<uint8_t>& from = vertex.at(a.slot);
        Bits4 v{0, 0, 0, 1};
        for (uint32_t n = 0; n < count; ++n) {
            v[n] = 0;
            for (uint32_t k = 0; k < bytes; ++k) if (a.offset + n * bytes + k < from.size()) v[n] |= uint32_t(from[a.offset + n * bytes + k]) << k * 8;
        }
        to.inputs[a.location] = v;
    }
}
inline void put_be(std::vector<uint8_t>& to, uint32_t word) { for (uint32_t n = 4; n--;) to.push_back(uint8_t(word >> n * 8)); }      // as the game's processor writes it

// A program that the translator refuses, with a word that has to be in the reason.
inline void refused(const ShaderKey& key, const char* reason) {
    const latte::Translated t = latte::translate(key);
    CHECK(t.shader.spirv.empty());
    const bool said = t.error.find(reason) != std::string::npos;
    CHECK(said);
    if (!said) std::printf("  \"%s\" is not in \"%s\"\n", reason, t.error.c_str());
}

}  // namespace shaders_kit
