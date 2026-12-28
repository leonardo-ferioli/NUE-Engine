// What the tests of this folder share: values with a type, shaders of one instruction, and a run that prints the module when it goes wrong.
#pragma once
#include "nue_legacy/spirv_kit/disassemble.hpp"
#include "nue_legacy/spirv_kit/evaluate.hpp"
#include "nue_legacy/spirv_kit/module.hpp"

#include "isa/opcodes.hpp"
#include "nue_test.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace kit {
using namespace nue::legacy::spirv;
using Words = Module::Words;

inline uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }
inline float number(uint32_t b) { return std::bit_cast<float>(b); }

struct Value { char kind; Words words; };                          // f float, i int, u uint, b bool; one word for each component
template <class... T> Value F(T... v) { return {'f', {bits(float(v))...}}; }
template <class... T> Value I(T... v) { return {'i', {uint32_t(int32_t(v))...}}; }
template <class... T> Value U(T... v) { return {'u', {uint32_t(v)...}}; }
template <class... T> Value B(T... v) { return {'b', {uint32_t(v ? 1 : 0)...}}; }
template <class... T> Bits4 floats(T... v) { return {bits(float(v))...}; }
template <class... T> Bits4 words(T... v) { return {uint32_t(v)...}; }

struct Shader : Module {
    explicit Shader(uint32_t execution_model = kFragment) : model(execution_model) {
        capability(CapShader);
        if (model == kFragment) execution_mode({7});               // OriginUpperLeft
        if (model == kCompute) execution_mode({17, 1, 1, 1});      // LocalSize
    }
    uint32_t model;

    Id scalar(char kind) { return kind == 'f' ? t_float() : kind == 'i' ? t_int() : kind == 'u' ? t_uint() : t_bool(); }
    Id type_of(const Value& v) { return t_vec(scalar(v.kind), uint32_t(v.words.size())); }
    Id make(const Value& v) {                                      // a constant
        Words parts;
        for (const uint32_t w : v.words) parts.push_back(v.kind == 'b' ? constant(w ? OpConstantTrue : OpConstantFalse, t_bool(), {}) : constant(OpConstant, scalar(v.kind), {w}));
        return parts.size() == 1 ? parts[0] : constant(OpConstantComposite, type_of(v), parts);
    }
    Id input(uint32_t location, Id type, bool flat = false) {      // its value
        const Id v = global(Input, type);
        decorate(v, {DecLocation, location});
        if (flat) decorate(v, {DecFlat});
        return op_id(OpLoad, type, {v});
    }
    Id output(uint32_t location, Id type) {                        // the variable
        const Id v = global(Output, type);
        decorate(v, {DecLocation, location});
        return v;
    }
    // Hands a value over at a location: a bool as 1 or 0.
    void give(uint32_t location, Id value, const Value& like) {
        if (like.kind == 'b') {
            const Value one{'u', Words(like.words.size(), 1)}, zero{'u', Words(like.words.size(), 0)};
            value = op_id(OpSelect, type_of(one), {value, make(one), make(zero)});
            op(OpStore, {output(location, type_of(one)), value});
        } else op(OpStore, {output(location, type_of(like)), value});
    }
    Id buffer(uint32_t storage, Id block, uint32_t binding) {      // the variable
        const Id v = global(storage, block);
        decorate(v, {DecDescriptorSet, 0});
        decorate(v, {DecBinding, binding});
        return v;
    }
    Id load(Id type, Id pointer) { return op_id(OpLoad, type, {pointer}); }
    Id at(uint32_t storage, Id type, Id base, const Words& indices) {        // a pointer to a part
        Words w{base};
        w.insert(w.end(), indices.begin(), indices.end());
        return op_id(OpAccessChain, t_ptr(storage, type), w);
    }
    Id block() { const Id id = new_id(); begin(id); return id; }   // goes on in a new block; the one before must have ended
    void begin(Id label) { op(OpLabel, {label}); }
    void go(Id label) { op(OpBranch, {label}); }
    // The condition is worked out before the call: nothing may stand between a merge instruction and its branch. `meet`: where the two ways come together.
    void choose(Id condition, Id yes, Id no, Id meet = 0) {
        if (meet) op(OpSelectionMerge, {meet, 0});
        op(OpBranchConditional, {condition, yes, no});
    }
    void loop(Id condition, Id yes, Id no, Id after, Id onward) {
        op(OpLoopMerge, {after, onward, 0});
        op(OpBranchConditional, {condition, yes, no});
    }
    Words done() { op(OpReturn, {}); return finish(model); }
};

// Runs a module that is expected to run. What goes wrong is printed with the module.
inline bool run(const Words& module, Invocation& io) {
    Evaluator e;
    std::string error;
    if (e.load(module, &error) && e.run(io, &error)) return true;
    std::printf("  %s\n%s", error.c_str(), disassemble(module).c_str());
    return false;
}
// Why a module is refused; empty when it is not.
inline std::string refusal(const Words& module) {
    Evaluator e;
    std::string error;
    return e.load(module, &error) ? std::string() : error;
}
// Why a module that is accepted does not run to its end; empty when it does.
inline std::string failure(const Words& module, Invocation& io) {
    Evaluator e;
    std::string error;
    if (!e.load(module, &error)) return "refused: " + error;
    return e.run(io, &error) ? std::string() : error;
}
inline bool has(const std::string& text, const std::string& part) {
    if (text.find(part) != std::string::npos) return true;
    std::printf("  \"%s\" does not have \"%s\"\n", text.c_str(), part.c_str());
    return false;
}

// Bit for bit, but that any NaN is as good as another. `ulps`: how many floats a result may be away.
inline bool same(const Value& wanted, const Bits4& got, const std::string& what, uint32_t ulps = 0) {
    bool good = true;
    for (size_t i = 0; i < wanted.words.size(); ++i) {
        const uint32_t w = wanted.words[i], g = got[i];
        if (w == g) continue;
        if (wanted.kind == 'f' && std::isnan(number(w)) && std::isnan(number(g))) continue;
        if (wanted.kind == 'f' && ulps && (w > g ? w - g : g - w) <= ulps) continue;
        if (wanted.kind == 'f') std::printf("  %s: component %d is %.9g (0x%08x), not %.9g (0x%08x)\n", what.c_str(), int(i), double(number(g)), unsigned(g), double(number(w)), unsigned(w));
        else std::printf("  %s: component %d is %d (0x%08x), not %d (0x%08x)\n", what.c_str(), int(i), int(g), unsigned(g), int(w), unsigned(w));
        good = false;
    }
    return good;
}

// What the instructions that `make` writes return.
template <class Make> bool yields(const Value& wanted, Make make, const std::string& what = "the result", uint32_t ulps = 0, std::vector<std::string>* undefined = nullptr) {
    Shader s;
    s.give(0, make(s), wanted);
    Invocation io;
    if (!run(s.done(), io)) return false;
    if (undefined) *undefined = io.undefined;
    else if (!io.undefined.empty()) { std::printf("  %s\n", io.undefined[0].c_str()); return false; }
    return same(wanted, io.outputs[0], what, ulps);
}

struct Operation { uint32_t op = 0, function = 0; };               // function: of GLSL.std.450
// One instruction with constants as its operands: its result, and what it did that SPIR-V leaves open.
inline bool gives(Operation o, const Value& wanted, const std::vector<Value>& operands, uint32_t ulps = 0, std::vector<std::string>* undefined = nullptr) {
    return yields(wanted, [&](Shader& s) {
        Words ids;
        for (const Value& v : operands) ids.push_back(s.make(v));
        return o.function ? s.ext(o.function, s.type_of(wanted), ids) : s.op_id(o.op, s.type_of(wanted), ids);
    }, o.function ? std::string(isa::name_of('x', o.function)) : isa::op_name(o.op), ulps, undefined);
}
}  // namespace kit

#define GIVES(op, wanted, ...) CHECK(kit::gives({op, 0}, wanted, {__VA_ARGS__}))
#define GLSL(function, wanted, ...) CHECK(kit::gives({OpExtInst, function}, wanted, {__VA_ARGS__}))
