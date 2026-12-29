// What the two shader generators write with: the kit's Module, and above it arithmetic in single numbers that works out what is known already. TEV stages are mostly
// zeros and ones; without this a program would carry them all to the driver. Everything before the first OpLabel lies in one block, where the same operation on the
// same values is written once.
#pragma once
#include "nue_legacy/spirv_kit/module.hpp"

#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nue::legacy::dol::gx::shaders {

using spirv::Id;

struct UniformMember { uint32_t offset, vectors; bool whole; };     // an array of vec4, or of ivec4 when `whole`

class Code {
public:
    explicit Code(spirv::ExecutionModel model);
    std::vector<uint32_t> finish() { return m.finish(model_); }     // after the last instruction, which ends the function

    spirv::Module m;

    // ---- types
    Id t_real(uint32_t n = 1) { return m.t_vec(m.t_float(), n); }
    Id t_whole(uint32_t n = 1) { return m.t_vec(m.t_int(), n); }

    // ---- whole numbers: 32 bits with sign, wrapping
    Id number(int32_t v);
    std::optional<int32_t> known(Id v) const;
    Id add(Id a, Id b);
    Id sub(Id a, Id b);
    Id mul(Id a, Id b);
    Id band(Id a, int32_t mask);
    Id bxor(Id a, Id b) { return m.pure(spirv::OpBitwiseXor, t_whole(), {a, b}); }
    Id shl(Id a, uint32_t n);
    Id shr(Id a, uint32_t n);                                       // keeps the sign
    Id shl_by(Id a, Id n) { return m.pure(spirv::OpShiftLeftLogical, t_whole(), {a, n}); }           // n: 0 to 31
    Id shr_by(Id a, Id n) { return m.pure(spirv::OpShiftRightArithmetic, t_whole(), {a, n}); }
    Id clamp(Id a, int32_t low, int32_t high);
    // Values that are known to lie in 0..255 are remembered: byte() costs nothing for them, nor does a clamp to that range.
    Id byte(Id a);
    Id is_byte(Id a) { bytes_.insert(a); return a; }

    // ---- truth
    Id truth(bool v) { return m.constant(v ? spirv::OpConstantTrue : spirv::OpConstantFalse, m.t_bool(), {}); }
    std::optional<bool> known_truth(Id v);
    Id equal(Id a, Id b);
    Id greater(Id a, Id b);
    Id both(Id a, Id b) { return m.pure(spirv::OpLogicalAnd, m.t_bool(), {a, b}); }
    Id either(Id a, Id b) { return m.pure(spirv::OpLogicalOr, m.t_bool(), {a, b}); }
    Id differ(Id a, Id b) { return m.pure(spirv::OpLogicalNotEqual, m.t_bool(), {a, b}); }
    Id negated(Id a) { return m.pure(spirv::OpLogicalNot, m.t_bool(), {a}); }
    Id select(Id condition, Id yes, Id no) { return choose(t_whole(), condition, yes, no); }
    Id select_real(Id condition, Id yes, Id no) { return choose(t_real(), condition, yes, no); }

    // ---- real numbers
    Id real(float v) { return m.f32(v); }
    Id fadd(Id a, Id b) { return m.pure(spirv::OpFAdd, t_real(), {a, b}); }
    Id fsub(Id a, Id b) { return m.pure(spirv::OpFSub, t_real(), {a, b}); }
    Id fmul(Id a, Id b) { return m.pure(spirv::OpFMul, t_real(), {a, b}); }
    Id fdiv(Id a, Id b) { return m.pure(spirv::OpFDiv, t_real(), {a, b}); }
    Id fequal(Id a, Id b) { return m.pure(spirv::OpFOrdEqual, m.t_bool(), {a, b}); }                 // false with a NaN
    Id fgreater(Id a, Id b) { return m.pure(spirv::OpFOrdGreaterThan, m.t_bool(), {a, b}); }
    Id fclamp(Id a, float low, float high) { return ext(spirv::GNClamp, t_real(), {a, real(low), real(high)}); }      // `low` for a NaN
    Id fmax(Id a, Id b) { return ext(spirv::GFMax, t_real(), {a, b}); }
    Id to_real(Id a) { return m.pure(spirv::OpConvertSToF, t_real(), {a}); }
    Id to_whole(Id a) { return m.pure(spirv::OpConvertFToS, t_whole(), {a}); }                       // towards 0; the value has to fit
    Id rounded(Id a) { return to_whole(ext(spirv::GRoundEven, t_real(), {a})); }
    Id ext(uint32_t function, Id type, std::initializer_list<Id> operands);                          // of GLSL.std.450

    // ---- vectors of real numbers
    Id vector(std::initializer_list<Id> scalars) { return m.construct(t_real(uint32_t(scalars.size())), scalars); }
    Id part(Id v, uint32_t component) { return m.extract(t_real(), v, component); }
    Id whole_part(Id v, uint32_t component) { return m.extract(t_whole(), v, component); }
    Id dot(Id a, Id b) { return m.pure(spirv::OpDot, t_real(), {a, b}); }

    // ---- what comes from outside. Values are read once
    Id input(uint32_t location, Id type);
    Id builtin_input(spirv::BuiltIn what, Id type);
    Id output(uint32_t location, Id type);                          // these three give the variable, to store to
    Id second_output(uint32_t location, Id type);                   // Index 1: the second source of blending
    Id builtin_output(spirv::BuiltIn what, Id type);
    void uniforms(uint32_t binding, std::span<const UniformMember> members);                         // one block
    Id uniform(uint32_t member, uint32_t index = 0) { return uniform_at(member, m.i32(int32_t(index))); }
    Id uniform_at(uint32_t member, Id index);                       // a vec4 or an ivec4; the index has to be inside
    Id whole_uniform(uint32_t member, uint32_t index, uint32_t component) { return whole_part(uniform(member, index), component); }
    Id real_uniform(uint32_t member, uint32_t index, uint32_t component) { return part(uniform(member, index), component); }

private:
    Id choose(Id type, Id condition, Id yes, Id no);
    Id whole(spirv::Opcode o, Id a, Id b) { return m.pure(o, t_whole(), {a, b}); }

    spirv::ExecutionModel model_;
    std::unordered_map<Id, int32_t> known_;
    std::unordered_set<Id> bytes_;
    std::map<spirv::Module::Words, Id> functions_;
    std::map<uint32_t, Id> inputs_, builtins_;
    std::map<uint32_t, bool> whole_members_;
    Id block_ = 0;
};

}  // namespace nue::legacy::dol::gx::shaders
