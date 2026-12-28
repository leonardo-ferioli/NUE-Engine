// The shaders of tests/legacy/d3d11x/shaders, translated to SPIR-V, and what is needed to run them: inputs and outputs by their HLSL semantics, resources by their
// Direct3D slots, and a texture that answers with all that it was asked.
#pragma once
#include "kit.hpp"
#include "nue_legacy/d3d11x/spirv.hpp"

#include <algorithm>
#include <cstring>
#include <map>

namespace translated {
using namespace kit;
namespace dx = nue::d3d11x;
using Slot = dx::BindingKind;

struct Translated {
    dx::dxbc::Shader source;
    dx::TranslatedShader result;

    uint32_t binding(Slot kind, uint32_t slot) const {
        for (const dx::ShaderBinding& b : result.bindings) if (b.kind == kind && b.slot == slot) return b.binding;
        return 0xffffffff;
    }
    // A constant buffer, whichever kind of buffer it became.
    uint32_t constants(uint32_t slot) const { return std::min(binding(Slot::ConstantBuffer, slot), binding(Slot::ConstantBufferStorage, slot)); }
    uint32_t slot(uint32_t binding) const {
        for (const dx::ShaderBinding& b : result.bindings) if (b.binding == binding) return b.slot;
        return 0xffffffff;
    }
};

inline Translated translate(std::span<const unsigned char> container, const dx::TranslateOptions& options = {}) {
    Translated s;
    CHECK(dx::dxbc::parse(std::as_bytes(container), s.source).ok);
    const dx::TranslateResult r = dx::translate(std::as_bytes(container), options, s.result);
    if (!r.ok) std::printf("  %s\n", r.error.c_str());
    CHECK(r.ok);
    return s;
}

inline const dx::dxbc::SignatureElement* element(const std::vector<dx::dxbc::SignatureElement>& signature, const std::string& semantic, uint32_t index) {
    for (const dx::dxbc::SignatureElement& e : signature) if (e.semantic == semantic && e.semantic_index == index) return &e;
    std::printf("  the shader has no %s%u\n", semantic.c_str(), unsigned(index));
    CHECK(false);
    return nullptr;
}
inline void put(Invocation& io, const Translated& s, const std::string& semantic, uint32_t index, const Words& words) {
    const auto* e = element(s.source.inputs, semantic, index);
    if (!e) return;
    uint32_t c = uint32_t(std::countr_zero(uint32_t(e->mask)));
    for (const uint32_t w : words) if (c < 4) io.inputs[e->reg][c++] = w;
}
// What a vertex shader gives to the next stage.
inline Words taken(const Invocation& io, const Translated& s, const std::string& semantic, uint32_t index) {
    const auto* e = element(s.source.outputs, semantic, index);
    Words words;
    if (!e || !io.outputs.contains(e->reg)) return words;
    for (uint32_t c = 0; c < 4; ++c) if (e->mask >> c & 1) words.push_back(io.outputs.at(e->reg)[c]);
    return words;
}

template <class T> std::vector<std::byte> bytes_of(const std::vector<T>& v) {
    std::vector<std::byte> b(v.size() * sizeof(T));
    if (!b.empty()) std::memcpy(b.data(), v.data(), b.size());
    return b;
}
inline Words float_words(const std::vector<float>& v) { Words w; for (const float f : v) w.push_back(bits(f)); return w; }

// Microsoft's compiler orders sums as it likes, so results are compared as numbers.
inline bool close_to(const std::string& what, const std::vector<double>& wanted, std::span<const uint32_t> got) {
    bool good = got.size() >= wanted.size();
    if (!good) std::printf("  %s: %d numbers instead of %d\n", what.c_str(), int(got.size()), int(wanted.size()));
    for (size_t i = 0; good && i < wanted.size(); ++i) {
        const double g = number(got[i]), difference = std::fabs(g - wanted[i]);
        if (difference <= 2e-5 * std::max(1.0, std::fabs(wanted[i]))) continue;
        std::printf("  %s: component %d is %.9g, not %.9g\n", what.c_str(), int(i), g, wanted[i]);
        good = false;
    }
    return good;
}
inline bool nothing_undefined(const Invocation& io) {
    for (const std::string& s : io.undefined) std::printf("  undefined: %s\n", s.c_str());
    return io.undefined.empty();
}

// A texture whose colour depends on everything in the request: an argument that arrives wrong, or not at all, changes it.
inline Vec4 picture(uint32_t texture, uint32_t sampler, const SampleRequest& r) {
    static constexpr double at[] = {0.71, 0.53, 0.31, 0.43}, dx[] = {0.29, 0.37, 0.41, 0.47}, dy[] = {0.59, 0.61, 0.67, 0.73}, offset[] = {0.079, 0.083, 0.089};
    double v = texture * 0.017 + sampler * 0.19 + r.lod * 0.11 + r.bias * 0.13 + r.reference * 0.23 + r.component * 0.31 + r.sample * 0.37 + r.dimension * 0.41;
    v += (r.gather ? 0.43 : 0) + (r.compare ? 0.47 : 0) + (r.fetch ? 0.53 : 0) + (r.has_lod ? 0.59 : 0) + (r.has_gradient ? 0.61 : 0) + (r.arrayed ? 0.67 : 0);
    for (size_t i = 0; i < 4; ++i) v += double(r.at[i]) * at[i] + double(r.dx[i]) * dx[i] + double(r.dy[i]) * dy[i];
    for (size_t i = 0; i < 3; ++i) v += r.offset[i] * offset[i];
    const auto wave = [&](double by) { return float(0.5 + 0.5 * std::sin(v * by)); };
    return {wave(1), wave(1.3), wave(1.7), wave(2.1)};
}
inline void show_pictures(Invocation& io, const Translated& s) {           // `s` lives longer than `io` is run
    io.sample = [&s](const SampleRequest& r) { return picture(s.slot(r.texture), r.fetch ? 0 : s.slot(r.sampler), r); };
}

inline bool run_four(const Translated& s, std::array<Invocation, 4>& quad) {
    Evaluator e;
    std::string error;
    if (e.load(s.result.spirv, &error) && e.run_quad(quad, &error)) return true;
    std::printf("  %s\n%s", error.c_str(), disassemble(s.result.spirv).c_str());
    return false;
}
}  // namespace translated

void check_stress_pixels(std::span<const unsigned char> container);     // stress.cpp
void check_stress_vertices(std::span<const unsigned char> container);
