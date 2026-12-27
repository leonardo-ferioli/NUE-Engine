// Runs a shader of this module on the CPU: a small interpreter of the SPIR-V that spirv/module.hpp writes, one vertex or one fragment at a time. The tests compare what the
// generators write with what the chip computes, without a renderer.
//
//   SpirvEval e(shader.spirv);
//   e.inputs[0] = {x, y, z, 1};  e.constants = constants;  e.sample = [&](uint32_t binding, const SpirvEval::Vec4& at, float lod) { return ...; };
//   CHECK(e.run());                                                 // false: the fragment was killed, or `error` says what the interpreter does not know
//   e.position, e.outputs[0] ...
//
// It knows scalars, vectors, arrays and structures of 32-bit words, one constant buffer, structured and unstructured branches, and the instructions below. Derivatives are 0.
#pragma once
#include "spirv/module.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace xbox_test {

// Writes a shader to <name>.spv in the folder of NUE_XBOX_SPIRV_DIR, where CI runs spirv-val over all of them. Without the variable: nothing.
inline void keep_shader(const std::string& name, std::span<const uint32_t> words) {
    const char* folder = std::getenv("NUE_XBOX_SPIRV_DIR");
    if (!folder || !*folder) return;
    std::ofstream out(std::filesystem::path(folder) / (name + ".spv"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(words.data()), std::streamsize(words.size() * 4));
}

class SpirvEval {
public:
    using Vec4 = std::array<float, 4>;
    using Words = std::vector<uint32_t>;

    explicit SpirvEval(std::span<const uint32_t> words) : words_(words.begin(), words.end()) { parse(); }

    std::string error;                                              // not empty: the module cannot be run
    // ---- what goes in. Inputs and outputs by location; an input that is not there is (0, 0, 0, 1)
    std::map<uint32_t, Vec4> inputs;
    std::vector<Vec4> constants;                                    // the constant buffer, b0. What the shader reads past its end is 0
    Vec4 frag_coord{0, 0, 0, 1};
    bool front_facing = true;
    uint32_t vertex_index = 0;
    std::function<Vec4(uint32_t binding, const Vec4& at, float lod)> sample;                    // of a texture's binding; lod is NaN when the shader names none
    std::function<float(uint32_t binding, const Vec4& at, float reference)> compare;            // shadow comparison
    // ---- what comes out
    std::map<uint32_t, Vec4> outputs;
    Vec4 position{};
    float point_size = 1, depth = 0;
    uint64_t steps = 0;                                             // instructions of the last run

    bool run() {
        using namespace nue::legacy::xbox::gfx;
        outputs.clear();
        steps = 0;
        if (!error.empty()) return false;
        for (auto& [id, v] : variables_) reset(id, v);
        bool killed = false;
        uint32_t block = 0, from = 0;
        for (size_t at = body_; at < words_.size();) {
            const uint32_t op = words_[at] & 0xFFFF, n = words_[at] >> 16;
            const uint32_t* o = words_.data() + at + 1;
            const uint32_t count = n - 1;
            if (++steps > 2'000'000) return fail("the shader does not end");
            const auto jump = [&](uint32_t label) { from = block; at = labels_[label]; };
            switch (op) {
                case spv::OpLabel: block = o[0]; break;
                case spv::OpFunctionEnd: case spv::OpReturn: collect(); return !killed;
                case spv::OpKill: return false;
                case spv::OpDemoteToHelperInvocation: killed = true; break;
                case spv::OpUnreachable: return fail("reached OpUnreachable");
                case spv::OpSelectionMerge: case spv::OpLoopMerge: case spv::OpName: break;
                case spv::OpBranch: jump(o[0]); continue;
                case spv::OpBranchConditional: jump(value(o[0])[0] ? o[1] : o[2]); continue;
                case spv::OpSwitch: {
                    uint32_t to = o[1];
                    for (uint32_t i = 2; i + 1 < count; i += 2) if (o[i] == value(o[0])[0]) { to = o[i + 1]; break; }
                    jump(to);
                    continue;
                }
                case spv::OpPhi: for (uint32_t i = 2; i + 1 < count; i += 2) if (o[i + 1] == from) next_phi_[o[1]] = value(o[i]); break;
                case spv::OpVariable: {
                    Variable& v = variables_[o[1]];
                    v = {types_[o[0]].element, o[2], count > 3 ? o[3] : 0, {}};
                    reset(o[1], v);
                    pointers_[o[1]] = {o[1], 0, v.type};
                    break;
                }
                case spv::OpStore: {
                    const Pointer p = pointers_[o[0]];
                    const Words& v = value(o[1]);
                    Words& m = variables_[p.variable].memory;
                    for (size_t i = 0; i < v.size() && p.at + i < m.size(); ++i) m[p.at + i] = v[i];
                    break;
                }
                case spv::OpAccessChain: {
                    Pointer p = pointers_[o[2]];
                    for (uint32_t i = 3; i < count; ++i) step(p.type, p.at, value(o[i])[0]);
                    pointers_[o[1]] = p;
                    break;
                }
                default: {
                    if (count < 2) return fail("instruction " + std::to_string(op));
                    Words r;
                    result_types_[o[1]] = o[0];
                    if (!compute(op, o, count, r)) return fail("instruction " + std::to_string(op) + (op == spv::OpExtInst ? ", function " + std::to_string(o[3]) : ""));
                    values_[o[1]] = std::move(r);
                }
            }
            if (op != spv::OpPhi && !next_phi_.empty()) { for (auto& [id, v] : next_phi_) values_[id] = v; next_phi_.clear(); }      // all of a block at once
            at += n;
            if (op == spv::OpPhi && (words_[at] & 0xFFFF) != spv::OpPhi) { for (auto& [id, v] : next_phi_) values_[id] = v; next_phi_.clear(); }
        }
        return fail("no return");
    }

private:
    struct Type { uint32_t op = 0, element = 0, count = 0, words = 0; std::vector<uint32_t> members; };
    struct Variable { uint32_t type = 0, storage = 0, initializer = 0; Words memory; };
    struct Pointer { uint32_t variable = 0, at = 0, type = 0; };

    static float f(uint32_t v) { return std::bit_cast<float>(v); }
    static uint32_t u(float v) { return std::bit_cast<uint32_t>(v); }
    bool fail(const std::string& why) { error = why; return false; }
    const Words& value(uint32_t id) { return values_[id]; }

    void parse() {
        using namespace nue::legacy::xbox::gfx;
        if (words_.size() < 5 || words_[0] != 0x07230203) { fail("not a SPIR-V module"); return; }
        for (size_t at = 5; at < words_.size();) {
            const uint32_t op = words_[at] & 0xFFFF, n = words_[at] >> 16;
            if (n == 0 || at + n > words_.size()) { fail("a damaged module"); return; }
            const uint32_t* o = words_.data() + at + 1;
            if (body_) { if (op == spv::OpLabel) labels_[o[0]] = at; at += n; continue; }
            switch (op) {
                case spv::OpTypeVoid: types_[o[0]] = {op, 0, 0, 0, {}}; break;
                case spv::OpTypeBool: case spv::OpTypeInt: case spv::OpTypeFloat: case spv::OpTypeSampler: types_[o[0]] = {op, 0, 0, 1, {}}; break;
                case spv::OpTypeImage: case spv::OpTypeSampledImage: types_[o[0]] = {op, 0, 0, 1, {}}; break;
                case spv::OpTypeVector: types_[o[0]] = {op, o[1], o[2], o[2], {}}; break;
                case spv::OpTypeArray: types_[o[0]] = {op, o[1], values_[o[2]][0], values_[o[2]][0] * types_[o[1]].words, {}}; break;
                case spv::OpTypeRuntimeArray: types_[o[0]] = {op, o[1], 0, 0, {}}; break;
                case spv::OpTypeStruct: {
                    Type t{op, 0, n - 2, 0, {o + 1, o + n - 1}};
                    for (const uint32_t m : t.members) t.words += types_[m].words;
                    types_[o[0]] = t;
                    break;
                }
                case spv::OpTypePointer: types_[o[0]] = {op, o[2], 0, 1, {}}; break;
                case spv::OpConstantTrue: values_[o[1]] = {1}; break;
                case spv::OpConstantFalse: values_[o[1]] = {0}; break;
                case spv::OpConstant: values_[o[1]] = Words(o + 2, o + n - 1); break;
                case spv::OpConstantNull: values_[o[1]] = Words(types_[o[0]].words, 0); result_types_[o[1]] = o[0]; break;
                case spv::OpConstantComposite: {
                    Words w;
                    for (uint32_t i = 2; i < n - 1; ++i) w.insert(w.end(), values_[o[i]].begin(), values_[o[i]].end());
                    values_[o[1]] = w;
                    result_types_[o[1]] = o[0];
                    break;
                }
                case spv::OpDecorate:
                    if (o[1] == spv::DecLocation) locations_[o[0]] = o[2];
                    if (o[1] == spv::DecBuiltIn) builtins_[o[0]] = o[2];
                    if (o[1] == spv::DecBinding) bindings_[o[0]] = o[2];
                    break;
                case spv::OpMemberDecorate: if (o[2] == spv::DecBuiltIn) member_builtins_[{o[0], o[1]}] = o[3]; break;
                case spv::OpVariable: variables_[o[1]] = {types_[o[0]].element, o[2], n > 4 ? o[3] : 0, {}}; pointers_[o[1]] = {o[1], 0, types_[o[0]].element}; break;
                case spv::OpFunction: body_ = at + n; break;
                default: break;
            }
            at += n;
        }
        if (!body_) fail("no function");
    }

    // The word offset and the type of a member or an element.
    void step(uint32_t& type, uint32_t& at, uint32_t index) {
        const Type& t = types_[type];
        if (!t.members.empty()) {
            for (uint32_t m = 0; m < index && m < t.members.size(); ++m) at += types_[t.members[m]].words;
            type = t.members[std::min<size_t>(index, t.members.size() - 1)];
            return;
        }
        at += index * types_[t.element].words;
        type = t.element;
    }

    void put(Words& to, const Vec4& v) { for (size_t i = 0; i < to.size() && i < 4; ++i) to[i] = u(v[i]); }
    void reset(uint32_t id, Variable& v) {
        using namespace nue::legacy::xbox::gfx;
        v.memory.assign(types_[v.type].words, 0);
        if (v.initializer) v.memory = value(v.initializer);
        if (v.storage == spv::Uniform) {
            v.memory.assign(std::max<size_t>(v.memory.size(), constants.size() * 4), 0);
            for (size_t i = 0; i < constants.size() * 4; ++i) v.memory[i] = u(constants[i / 4][i % 4]);
        } else if (v.storage == spv::UniformConstant) {
            v.memory.assign(1, bindings_.count(id) ? bindings_[id] : 0);
        } else if (v.storage == spv::Input) {
            if (const auto b = builtins_.find(id); b != builtins_.end()) {
                if (b->second == spv::BiFragCoord) put(v.memory, frag_coord);
                if (b->second == spv::BiFrontFacing) v.memory[0] = front_facing;
                if (b->second == spv::BiVertexIndex) v.memory[0] = vertex_index;
            } else if (const auto l = locations_.find(id); l != locations_.end()) {
                const auto given = inputs.find(l->second);
                put(v.memory, given == inputs.end() ? Vec4{0, 0, 0, 1} : given->second);
            }
        }
    }
    void collect_builtin(uint32_t which, const Words& m, uint32_t at) {
        using namespace nue::legacy::xbox::gfx;
        if (which == spv::BiPosition) for (uint32_t i = 0; i < 4 && at + i < m.size(); ++i) position[i] = f(m[at + i]);
        if (which == spv::BiPointSize && at < m.size()) point_size = f(m[at]);
        if (which == spv::BiFragDepth && at < m.size()) depth = f(m[at]);
    }
    void collect() {
        using namespace nue::legacy::xbox::gfx;
        for (const auto& [id, v] : variables_) {
            if (v.storage != spv::Output) continue;
            if (const auto b = builtins_.find(id); b != builtins_.end()) collect_builtin(b->second, v.memory, 0);
            else if (const auto l = locations_.find(id); l != locations_.end()) {
                Vec4 out{0, 0, 0, 1};
                for (size_t i = 0; i < 4 && i < v.memory.size(); ++i) out[i] = f(v.memory[i]);
                outputs[l->second] = out;
            } else {
                uint32_t at = 0;                                    // the block of built-in outputs
                const Type& t = types_[v.type];
                for (uint32_t m = 0; m < t.members.size(); ++m) {
                    if (const auto b = member_builtins_.find({v.type, m}); b != member_builtins_.end()) collect_builtin(b->second, v.memory, at);
                    at += types_[t.members[m]].words;
                }
            }
        }
    }

    // Everything with a result. o[0] is its type, o[1] its id.
    bool compute(uint32_t op, const uint32_t* o, uint32_t count, Words& r) {
        using namespace nue::legacy::xbox::gfx;
        const auto arg = [&](uint32_t i) -> const Words& { return value(o[i]); };
        const auto each1 = [&](auto fn) { const Words& a = arg(2); r.resize(a.size()); for (size_t i = 0; i < a.size(); ++i) r[i] = fn(a[i]); return true; };
        const auto each2 = [&](auto fn) {
            const Words &a = arg(2), &b = arg(3);
            if (a.size() != b.size()) return false;
            r.resize(a.size());
            for (size_t i = 0; i < a.size(); ++i) r[i] = fn(a[i], b[i]);
            return true;
        };
        const auto float1 = [&](auto fn) { return each1([&](uint32_t a) { return u(fn(f(a))); }); };
        const auto float2 = [&](auto fn) { return each2([&](uint32_t a, uint32_t b) { return u(fn(f(a), f(b))); }); };
        const auto test2 = [&](auto fn) { return each2([&](uint32_t a, uint32_t b) { return uint32_t(fn(f(a), f(b))); }); };
        const auto nan2 = [](float a, float b) { return std::isnan(a) || std::isnan(b); };
        switch (op) {
            case spv::OpLoad: {
                const Pointer p = pointers_[o[2]];
                const Words& m = variables_[p.variable].memory;
                r.assign(types_[p.type].words, 0);
                for (size_t i = 0; i < r.size() && p.at + i < m.size(); ++i) r[i] = m[p.at + i];
                return true;
            }
            case spv::OpCompositeExtract: case spv::OpVectorExtractDynamic: {
                if (op == spv::OpVectorExtractDynamic) { const uint32_t i = arg(3)[0]; r = {i < arg(2).size() ? arg(2)[i] : 0}; return true; }
                const uint32_t size = types_[o[0]].words;
                uint32_t at = 0;
                uint32_t type = result_types_[o[2]];
                for (uint32_t i = 3; i < count; ++i) step(type, at, o[i]);
                r.assign(size, 0);
                for (uint32_t i = 0; i < size && at + i < arg(2).size(); ++i) r[i] = arg(2)[at + i];
                return true;
            }
            case spv::OpCompositeInsert: {
                uint32_t type = o[0], at = 0;
                for (uint32_t i = 4; i < count; ++i) step(type, at, o[i]);
                r = arg(3);
                for (size_t i = 0; i < arg(2).size() && at + i < r.size(); ++i) r[at + i] = arg(2)[i];
                return true;
            }
            case spv::OpCompositeConstruct: for (uint32_t i = 2; i < count; ++i) r.insert(r.end(), arg(i).begin(), arg(i).end()); return true;
            case spv::OpVectorShuffle:
                for (uint32_t i = 4; i < count; ++i) {
                    const size_t a = arg(2).size();
                    r.push_back(o[i] == 0xFFFFFFFF ? 0 : o[i] < a ? arg(2)[o[i]] : arg(3)[o[i] - a]);
                }
                return true;
            case spv::OpBitcast: r = arg(2); return true;
            case spv::OpSelect: {
                const Words& c = arg(2);
                r.resize(arg(3).size());
                for (size_t i = 0; i < r.size(); ++i) r[i] = c[c.size() == 1 ? 0 : i] ? arg(3)[i] : arg(4)[i];
                return true;
            }

            case spv::OpFNegate: return each1([](uint32_t a) { return a ^ 0x80000000u; });
            case spv::OpSNegate: return each1([](uint32_t a) { return 0u - a; });
            case spv::OpNot: return each1([](uint32_t a) { return ~a; });
            case spv::OpLogicalNot: return each1([](uint32_t a) { return uint32_t(a == 0); });
            case spv::OpIsNan: return each1([](uint32_t a) { return uint32_t(std::isnan(f(a))); });
            case spv::OpIsInf: return each1([](uint32_t a) { return uint32_t(std::isinf(f(a))); });
            case spv::OpConvertFToS: return each1([](uint32_t a) { return std::isnan(f(a)) ? 0u : uint32_t(int32_t(std::clamp(double(f(a)), -2147483648.0, 2147483647.0))); });
            case spv::OpConvertFToU: return each1([](uint32_t a) { return std::isnan(f(a)) ? 0u : uint32_t(std::clamp(double(f(a)), 0.0, 4294967295.0)); });
            case spv::OpConvertSToF: return each1([](uint32_t a) { return u(float(int32_t(a))); });
            case spv::OpConvertUToF: return each1([](uint32_t a) { return u(float(a)); });
            case spv::OpBitCount: return each1([](uint32_t a) { return uint32_t(std::popcount(a)); });
            case spv::OpAny: { uint32_t any = 0; for (const uint32_t v : arg(2)) any |= v; r = {uint32_t(any != 0)}; return true; }
            case spv::OpAll: { bool all = true; for (const uint32_t v : arg(2)) all = all && v; r = {uint32_t(all)}; return true; }
            case spv::OpDPdx: case spv::OpDPdy: case spv::OpDPdxFine: case spv::OpDPdyFine: case spv::OpDPdxCoarse: case spv::OpDPdyCoarse: return each1([](uint32_t) { return 0u; });

            case spv::OpFAdd: return float2([](float a, float b) { return a + b; });
            case spv::OpFSub: return float2([](float a, float b) { return a - b; });
            case spv::OpFMul: return float2([](float a, float b) { return a * b; });
            case spv::OpFDiv: return float2([](float a, float b) { return a / b; });
            case spv::OpFRem: return float2([](float a, float b) { return std::fmod(a, b); });
            case spv::OpFMod: return float2([](float a, float b) { return a - b * std::floor(a / b); });
            case spv::OpVectorTimesScalar: { const float s = f(arg(3)[0]); return float1([s](float a) { return a * s; }); }
            case spv::OpDot: { float sum = 0; for (size_t i = 0; i < arg(2).size(); ++i) sum += f(arg(2)[i]) * f(arg(3)[i]); r = {u(sum)}; return true; }

            case spv::OpIAdd: return each2([](uint32_t a, uint32_t b) { return a + b; });
            case spv::OpISub: return each2([](uint32_t a, uint32_t b) { return a - b; });
            case spv::OpIMul: return each2([](uint32_t a, uint32_t b) { return a * b; });
            case spv::OpUDiv: return each2([](uint32_t a, uint32_t b) { return b ? a / b : 0; });
            case spv::OpUMod: return each2([](uint32_t a, uint32_t b) { return b ? a % b : 0; });
            case spv::OpSDiv: return each2([](uint32_t a, uint32_t b) { return b ? uint32_t(int64_t(int32_t(a)) / int32_t(b)) : 0; });
            case spv::OpBitwiseAnd: case spv::OpLogicalAnd: return each2([](uint32_t a, uint32_t b) { return a & b; });
            case spv::OpBitwiseOr: case spv::OpLogicalOr: return each2([](uint32_t a, uint32_t b) { return a | b; });
            case spv::OpBitwiseXor: return each2([](uint32_t a, uint32_t b) { return a ^ b; });
            case spv::OpShiftLeftLogical: return each2([](uint32_t a, uint32_t b) { return a << (b & 31); });
            case spv::OpShiftRightLogical: return each2([](uint32_t a, uint32_t b) { return a >> (b & 31); });
            case spv::OpShiftRightArithmetic: return each2([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) >> (b & 31)); });
            case spv::OpBitFieldUExtract: { const uint32_t first = arg(3)[0], bits = arg(4)[0]; return each1([=](uint32_t a) { return uint32_t(uint64_t(a) >> first & ((1ull << bits) - 1)); }); }

            case spv::OpIEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(a == b); });
            case spv::OpINotEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(a != b); });
            case spv::OpUGreaterThan: return each2([](uint32_t a, uint32_t b) { return uint32_t(a > b); });
            case spv::OpUGreaterThanEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(a >= b); });
            case spv::OpULessThan: return each2([](uint32_t a, uint32_t b) { return uint32_t(a < b); });
            case spv::OpULessThanEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(a <= b); });
            case spv::OpSGreaterThan: return each2([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) > int32_t(b)); });
            case spv::OpSGreaterThanEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) >= int32_t(b)); });
            case spv::OpSLessThan: return each2([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) < int32_t(b)); });
            case spv::OpSLessThanEqual: return each2([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) <= int32_t(b)); });
            case spv::OpFOrdEqual: return test2([](float a, float b) { return a == b; });
            case spv::OpFOrdNotEqual: return test2([&](float a, float b) { return !nan2(a, b) && a != b; });
            case spv::OpFOrdLessThan: return test2([](float a, float b) { return a < b; });
            case spv::OpFOrdLessThanEqual: return test2([](float a, float b) { return a <= b; });
            case spv::OpFOrdGreaterThan: return test2([](float a, float b) { return a > b; });
            case spv::OpFOrdGreaterThanEqual: return test2([](float a, float b) { return a >= b; });
            case spv::OpFUnordEqual: return test2([&](float a, float b) { return nan2(a, b) || a == b; });
            case spv::OpFUnordNotEqual: return test2([](float a, float b) { return a != b; });
            case spv::OpFUnordLessThan: return test2([](float a, float b) { return !(a >= b); });
            case spv::OpFUnordLessThanEqual: return test2([](float a, float b) { return !(a > b); });
            case spv::OpFUnordGreaterThan: return test2([](float a, float b) { return !(a <= b); });
            case spv::OpFUnordGreaterThanEqual: return test2([](float a, float b) { return !(a < b); });

            case spv::OpSampledImage: r = arg(2); return true;                                  // the texture's binding
            case spv::OpImageSampleImplicitLod: case spv::OpImageSampleExplicitLod: {
                if (!sample) return false;
                const bool named = op == spv::OpImageSampleExplicitLod && count > 5 && o[4] & spv::IoLod;
                const Vec4 v = sample(arg(2)[0], coordinate(arg(3)), named ? f(arg(o[4] & spv::IoBias ? 6 : 5)[0]) : std::numeric_limits<float>::quiet_NaN());
                for (const float c : v) r.push_back(u(c));
                return true;
            }
            case spv::OpImageSampleDrefImplicitLod: case spv::OpImageSampleDrefExplicitLod:
                if (!compare) return false;
                r = {u(compare(arg(2)[0], coordinate(arg(3)), f(arg(4)[0])))};
                return true;

            case spv::OpExtInst: return extended(o, r);
            default: return false;
        }
    }
    static Vec4 coordinate(const Words& w) { Vec4 v{}; for (size_t i = 0; i < 4 && i < w.size(); ++i) v[i] = f(w[i]); return v; }

    // GLSL.std.450. o[3] is the function, its arguments begin at o[4].
    bool extended(const uint32_t* o, Words& r) {
        using namespace nue::legacy::xbox::gfx;
        const Words& a = value(o[4]);
        const auto one = [&](auto fn) { r.resize(a.size()); for (size_t i = 0; i < a.size(); ++i) r[i] = u(fn(f(a[i]))); return true; };
        const auto two = [&](auto fn) { const Words& b = value(o[5]); r.resize(a.size()); for (size_t i = 0; i < a.size(); ++i) r[i] = u(fn(f(a[i]), f(b[i]))); return true; };
        const auto three = [&](auto fn) {
            const Words &b = value(o[5]), &c = value(o[6]);
            r.resize(a.size());
            for (size_t i = 0; i < a.size(); ++i) r[i] = u(fn(f(a[i]), f(b[i]), f(c[i])));
            return true;
        };
        const auto whole2 = [&](auto fn) { const Words& b = value(o[5]); r.resize(a.size()); for (size_t i = 0; i < a.size(); ++i) r[i] = fn(a[i], b[i]); return true; };
        const auto length = [](const Words& v) { float sum = 0; for (const uint32_t c : v) sum += f(c) * f(c); return std::sqrt(sum); };
        switch (o[3]) {
            case spv::GRoundEven: return one([](float v) { return std::nearbyint(v); });
            case spv::GTrunc: return one([](float v) { return std::trunc(v); });
            case spv::GFAbs: return one([](float v) { return std::fabs(v); });
            case spv::GFSign: return one([](float v) { return v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f; });
            case spv::GFloor: return one([](float v) { return std::floor(v); });
            case spv::GCeil: return one([](float v) { return std::ceil(v); });
            case spv::GFract: return one([](float v) { return v - std::floor(v); });
            case spv::GSin: return one([](float v) { return std::sin(v); });
            case spv::GCos: return one([](float v) { return std::cos(v); });
            case spv::GExp: return one([](float v) { return std::exp(v); });
            case spv::GLog: return one([](float v) { return std::log(v); });
            case spv::GExp2: return one([](float v) { return std::exp2(v); });
            case spv::GLog2: return one([](float v) { return std::log2(v); });
            case spv::GSqrt: return one([](float v) { return std::sqrt(v); });
            case spv::GInverseSqrt: return one([](float v) { return 1.0f / std::sqrt(v); });
            case spv::GPow: return two([](float x, float y) { return std::pow(x, y); });
            case spv::GFMin: case spv::GNMin: return two([](float x, float y) { return std::fmin(x, y); });
            case spv::GFMax: case spv::GNMax: return two([](float x, float y) { return std::fmax(x, y); });
            case spv::GFClamp: case spv::GNClamp: return three([](float x, float low, float high) { return std::fmin(std::fmax(x, low), high); });
            case spv::GFMix: return three([](float x, float y, float t) { return x * (1 - t) + y * t; });
            case spv::GFma: return three([](float x, float y, float z) { return std::fma(x, y, z); });
            case spv::GUMin: return whole2([](uint32_t x, uint32_t y) { return std::min(x, y); });
            case spv::GUMax: return whole2([](uint32_t x, uint32_t y) { return std::max(x, y); });
            case spv::GSMin: return whole2([](uint32_t x, uint32_t y) { return uint32_t(std::min(int32_t(x), int32_t(y))); });
            case spv::GSMax: return whole2([](uint32_t x, uint32_t y) { return uint32_t(std::max(int32_t(x), int32_t(y))); });
            case spv::GLength: r = {u(length(a))}; return true;
            case spv::GNormalize: { const float l = length(a); return one([l](float v) { return v / l; }); }
            case spv::GReflect: {
                const Words& n = value(o[5]);
                float dot = 0;
                for (size_t i = 0; i < a.size(); ++i) dot += f(a[i]) * f(n[i]);
                return two([dot](float x, float y) { return x - 2 * dot * y; });
            }
            default: return false;
        }
    }

    Words words_;
    size_t body_ = 0;                                               // the first instruction of the function
    std::unordered_map<uint32_t, Type> types_;
    std::unordered_map<uint32_t, Words> values_;
    std::unordered_map<uint32_t, uint32_t> result_types_;           // of composites: what CompositeExtract walks through
    std::unordered_map<uint32_t, Pointer> pointers_;
    std::unordered_map<uint32_t, Variable> variables_;
    std::unordered_map<uint32_t, size_t> labels_;
    std::unordered_map<uint32_t, uint32_t> locations_, builtins_, bindings_;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> member_builtins_;
    std::map<uint32_t, Words> next_phi_;
};

}  // namespace xbox_test
