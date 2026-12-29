// Vertex programs for the tests: slots put together field by field, and the same slots run by the interpreter of third_party/nv2a_vsh_cpu, by the shader that the module
// writes for them, or both. The fields that a slot does not use hold what the known assemblers put there.
#pragma once
#include "nue_test.h"
#include "spirv_eval.hpp"

#include "interface.hpp"
#include "nv2a_vsh_emulator.h"
#include "vertex/layout.hpp"
#include "vertex/program_decode.hpp"

#include <initializer_list>
#include <random>

namespace xbox_test {

using nue::legacy::xbox::gfx::Constants;
using nue::legacy::xbox::gfx::KelvinState;
using nue::legacy::xbox::gfx::vtx::Ilu;
using nue::legacy::xbox::gfx::vtx::Mac;
using Vec4 = std::array<float, 4>;

// ---- slots
struct In {
    uint32_t type = 2, index = 0, swizzle = 0x1B;                   // v0.xyzw
    bool negated = false;
    In operator-() const { In i = *this; i.negated = !i.negated; return i; }
    // "x", "wzyx": a single letter stands for all four
    In s(const char* letters) const {
        In i = *this;
        i.swizzle = 0;
        for (unsigned n = 0; n < 4; ++n) { const char l = letters[1] ? letters[n] : letters[0]; i.swizzle = i.swizzle << 2 | (l == 'x' ? 0u : l == 'y' ? 1u : l == 'z' ? 2u : 3u); }
        return i;
    }
};
inline In r(uint32_t n) { return {1, n, 0x1B, false}; }
inline In v(uint32_t n) { return {2, n, 0x1B, false}; }
inline In c(uint32_t n) { return {3, n, 0x1B, false}; }

inline uint32_t mask_bits(const char* letters) {
    uint32_t bits = 0;
    for (; *letters; ++letters) bits |= *letters == 'x' ? 8u : *letters == 'y' ? 4u : *letters == 'z' ? 2u : 1u;
    return bits;
}

struct Slot {
    std::array<uint32_t, 4> w{0, 0x1Bu, 2u << 26 | 0x1Bu << 17 | 2u << 11 | 0x1Bu << 2, 2u << 28 | 7u << 20};

    Slot& mac(Mac op, In a, In b = {}, In c_ = {}) { w[1] |= uint32_t(op) << 21; put_a(a); if (reads_b(op)) put_b(b); if (op == Mac::Mad) put_c(c_); if (op == Mac::Add) put_c(b); return *this; }
    Slot& ilu(Ilu op, In c_) { w[1] |= uint32_t(op) << 25; put_c(c_); return *this; }
    Slot& to_r(uint32_t n, const char* mask) { w[3] = (w[3] & ~(15u << 20)) | n << 20 | mask_bits(mask) << 24; return *this; }         // of the MAC
    Slot& ilu_to_r(uint32_t n, const char* mask) { w[3] = (w[3] & ~(15u << 20)) | n << 20 | mask_bits(mask) << 16; return *this; }     // alone
    Slot& ilu_to_r1(const char* mask) { w[3] |= mask_bits(mask) << 16; return *this; }                                                  // beside a MAC operation
    Slot& to_o(uint32_t n, const char* mask, bool of_ilu = false) { w[3] |= n << 3 | 1u << 11 | mask_bits(mask) << 12 | (of_ilu ? 4u : 0u); return *this; }
    Slot& to_c(uint32_t n, const char* mask, bool of_ilu = false) { w[3] |= n << 3 | mask_bits(mask) << 12 | (of_ilu ? 4u : 0u); return *this; }
    Slot& relative() { w[3] |= 2; return *this; }
    Slot& last() { w[3] |= 1; return *this; }

    static bool reads_b(Mac op) { return op != Mac::Mov && op != Mac::Arl && op != Mac::Add; }

private:
    // A slot names one input and one constant for all its operands.
    void number(In i) {
        if (i.type == 2) w[1] = (w[1] & ~(15u << 9)) | i.index << 9;
        if (i.type == 3) w[1] = (w[1] & ~(255u << 13)) | i.index << 13;
    }
    void put_a(In i) { number(i); w[1] = (w[1] & ~0x1FFu) | i.swizzle | uint32_t(i.negated) << 8; w[2] = (w[2] & 0x03FFFFFFu) | i.type << 26 | (i.type == 1 ? i.index << 28 : 0u); }
    void put_b(In i) { number(i); w[2] = (w[2] & ~0x03FFF800u) | i.type << 11 | (i.type == 1 ? i.index << 13 : 0u) | i.swizzle << 17 | uint32_t(i.negated) << 25; }
    void put_c(In i) {
        number(i);
        const uint32_t n = i.type == 1 ? i.index : 0;
        w[2] = (w[2] & ~0x7FFu) | n >> 2 | i.swizzle << 2 | uint32_t(i.negated) << 10;
        w[3] = (w[3] & 0x0FFFFFFFu) | i.type << 28 | (n & 3) << 30;
    }
};
using Program = std::vector<Slot>;

// ---- a state with a program, and what the shader makes of a vertex
inline KelvinState state_with(const Program& program) {
    KelvinState s;
    s.registers[nue::legacy::xbox::gfx::kVertexMode / 4] = 2;
    for (size_t n = 0; n < program.size(); ++n) s.program[n] = program[n].w;
    return s;
}
inline void set(KelvinState& s, uint32_t method, uint32_t value) { s.registers[method / 4] = value; }
inline void setf(KelvinState& s, uint32_t method, float value) { std::memcpy(&s.registers[method / 4], &value, 4); }
inline void setf(KelvinState& s, uint32_t method, std::initializer_list<float> values) { for (const float f : values) { setf(s, method, f); method += 4; } }

struct Ran {
    std::map<uint32_t, Vec4> out;                                   // by location
    Vec4 position{};
    float point_size = 0;
    bool ok = false;
};
class Shader {
public:
    // Every attribute comes with the vertex, unless `attributes` says otherwise.
    explicit Shader(const KelvinState& s, const char* name = nullptr, uint32_t attributes = 0xFFFF, nue::legacy::xbox::gfx::TargetSize target = {640, 480})
        : made(nue::legacy::xbox::gfx::vertex_shader(nue::legacy::xbox::gfx::vertex_key(s, attributes))), eval_(made.spirv) {
        nue::legacy::xbox::gfx::vertex_constants(s, target, eval_.constants);
        CHECK_EQ(made.bindings.size(), size_t(1));
        eval_.constants.resize(made.bindings[0].size / 16);         // what the shader says it can see
        if (name) keep_shader(name, made.spirv);
    }
    Ran run(const std::array<Vec4, 16>& attribute) {
        for (uint32_t n = 0; n < 16; ++n) eval_.inputs[n] = attribute[n];
        Ran out;
        out.ok = eval_.run();
        if (!out.ok) std::printf("  the shader does not run: %s\n", eval_.error.c_str());
        CHECK(out.ok);
        out.out = eval_.outputs;
        out.position = eval_.position;
        out.point_size = eval_.point_size;
        return out;
    }
    const nue::d3d11x::TranslatedShader made;

private:
    SpirvEval eval_;
};

// ---- the interpreter
struct Interpreted {
    Nv2aVshCPUFullExecutionState registers{};
    Vec4 output(uint32_t n) const { return {registers.output_regs[4 * n], registers.output_regs[4 * n + 1], registers.output_regs[4 * n + 2], registers.output_regs[4 * n + 3]}; }
};
// `watch` sees the registers after each slot and may stop. False: stopped.
template <class Watch> bool interpret(const KelvinState& s, const std::array<Vec4, 16>& attribute, Interpreted& to, Watch&& watch) {
    Nv2aVshExecutionState run = nv2a_vsh_emu_initialize_full_execution_state(&to.registers);
    std::memcpy(to.registers.input_regs, attribute.data(), sizeof to.registers.input_regs);
    std::memcpy(to.registers.context_regs, s.constants.data(), sizeof to.registers.context_regs);
    std::memset(to.registers.temp_regs, 0, sizeof to.registers.temp_regs);
    for (uint32_t n = 0; n < 13; ++n) for (uint32_t k = 0; k < 4; ++k) to.registers.output_regs[4 * n + k] = k == 3 ? 1.0f : 0.0f;
    to.registers.address_reg[0] = 0;
    for (const auto& words : s.program) {
        Nv2aVshStep step{};
        CHECK_EQ(int(nv2a_vsh_parse_step(&step, words.data())), int(NV2AVPR_SUCCESS));
        if (step.mac.opcode == NV2AOP_ARL) step.mac.outputs[0].writemask = NV2AWM_X;                // it leaves the mask empty and would write nothing
        nv2a_vsh_emu_apply(&run, &step);
        if (!watch(to.registers)) return false;
        if (step.is_final) break;
    }
    return true;
}

// ---- numbers
inline float from_bits(uint32_t b) { return std::bit_cast<float>(b); }
inline constexpr float kInf = std::numeric_limits<float>::infinity(), kNaN = std::numeric_limits<float>::quiet_NaN();
// Not a number equals not a number, whatever its bits; the two zeros are the same, and so is what the chip would have made 0.
inline bool agree(float a, float b, float relative = 1e-5f) {
    if (std::isnan(a) || std::isnan(b)) return std::isnan(a) && std::isnan(b);
    if (std::isinf(a) || std::isinf(b)) return a == b;
    return std::fabs(a - b) <= std::max(relative * std::max(std::fabs(a), std::fabs(b)), 1.17549435e-38f);
}
inline bool agree(const Vec4& a, const Vec4& b, float relative = 1e-5f) { for (uint32_t n = 0; n < 4; ++n) if (!agree(a[n], b[n], relative)) return false; return true; }
inline void print(const char* what, const Vec4& a) { std::printf("    %s: %.9g %.9g %.9g %.9g\n", what, double(a[0]), double(a[1]), double(a[2]), double(a[3])); }

// The same numbers on every host: the distributions of <random> are not.
class Random {
public:
    explicit Random(uint32_t seed) : engine_(seed) {}
    uint32_t below(uint32_t n) { return uint32_t(uint64_t(engine_()) * n >> 32); }
    float between(float low, float high) { return low + (high - low) * (float(engine_() >> 8) / 16777216.0f); }
    bool coin() { return below(2) == 1; }
    Vec4 vector(float low, float high) { Vec4 v; for (float& f : v) f = between(low, high); return v; }

private:
    std::mt19937 engine_;
};

}  // namespace xbox_test
