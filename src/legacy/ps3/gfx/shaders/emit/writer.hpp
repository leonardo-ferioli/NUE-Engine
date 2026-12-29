// What both translators write with: the SPIR-V module, and on top of it the operations of programs whose registers are four floats.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/spirv_kit/module.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::ps3::rsx::shaders {

using spirv::Id;
using Swizzle = std::array<uint8_t, 4>;
inline constexpr Swizzle kIdentity{0, 1, 2, 3};

struct Unsupported { std::string what; };             // caught by translate_*: it becomes Translated::error
[[noreturn]] inline void fail(std::string what) { throw Unsupported{std::move(what)}; }

class Writer : public spirv::Module {
public:
    // ---- types and constants; n is a number of components
    Id floats(uint32_t n = 4) { return t_vec(t_float(), n); }
    Id uints(uint32_t n = 4) { return t_vec(t_uint(), n); }
    Id ints(uint32_t n = 4) { return t_vec(t_int(), n); }
    Id bools(uint32_t n = 4) { return t_vec(t_bool(), n); }
    Id number(float v, uint32_t n = 4) { return same(floats(n), f32(v), n); }
    Id number(float x, float y, float z, float w) { return constant(spirv::OpConstantComposite, floats(), {f32(x), f32(y), f32(z), f32(w)}); }
    Id word(uint32_t v, uint32_t n = 4) { return same(uints(n), u32(v), n); }
    Id whole(int32_t v, uint32_t n = 4) { return same(ints(n), i32(v), n); }
    Id infinity(uint32_t n = 4);
    Id not_a_number();                                // one component, made from its bits

    // ---- variables of the whole module, so that a program's subroutines see its registers
    Id register_of(Id type) { return global(spirv::Private, type, null_of(type)); }
    Id register_of(Id type, Id initial) { return global(spirv::Private, type, initial); }
    Id load(Id type, Id pointer) { return op_id(spirv::OpLoad, type, {pointer}); }
    void store(Id pointer, Id value) { op(spirv::OpStore, {pointer, value}); }
    Id at(uint32_t storage, Id type, Id base, const Words& indices);          // a pointer to a part

    // ---- parts of vectors
    Id part(Id v, uint32_t component) { return extract(t_float(), v, component); }
    Id first(Id v, uint32_t n);                       // the first n of four floats
    Id first_words(Id v, uint32_t n);                 // the same of four words
    Id swizzle(Id v, const Swizzle& s);
    Id spread(Id scalar, uint32_t n = 4) { return n == 1 ? scalar : construct(floats(n), Words(n, scalar)); }
    Id spread_bool(Id b, uint32_t n = 4) { return n == 1 ? b : construct(bools(n), Words(n, b)); }
    Id join(Id x, Id y, Id z, Id w) { return construct(floats(), {x, y, z, w}); }
    Id merge(Id before, Id after, uint32_t mask) { return merge(floats(), before, after, mask); }        // the components of the mask from `after`
    Id merge(Id type, Id before, Id after, uint32_t mask);

    // ---- arithmetic
    Id add(Id a, Id b, uint32_t n = 4) { return pure(spirv::OpFAdd, floats(n), {a, b}); }
    Id subtract(Id a, Id b, uint32_t n = 4) { return pure(spirv::OpFSub, floats(n), {a, b}); }
    Id multiply(Id a, Id b, uint32_t n = 4) { return pure(spirv::OpFMul, floats(n), {a, b}); }
    Id divide(Id a, Id b, uint32_t n = 4) { return pure(spirv::OpFDiv, floats(n), {a, b}); }
    Id negate(Id a, uint32_t n = 4) { return pure(spirv::OpFNegate, floats(n), {a}); }
    Id absolute(Id a, uint32_t n = 4) { return ext(spirv::GFAbs, floats(n), {a}); }
    Id dot(Id a, Id b, uint32_t n) { return pure(spirv::OpDot, t_float(), {first(a, n), first(b, n)}); }
    Id choose(Id condition, Id yes, Id no, uint32_t n = 4) { return pure(spirv::OpSelect, floats(n), {condition, yes, no}); }       // condition: n bools
    Id compare(uint32_t op, Id a, Id b, uint32_t n = 4) { return pure(op, bools(n), {a, b}); }
    Id one_or_zero(Id condition, uint32_t n = 4) { return choose(condition, number(1, n), number(0, n), n); }
    Id both(Id a, Id b, uint32_t n = 1) { return pure(spirv::OpLogicalAnd, bools(n), {a, b}); }
    Id either(Id a, Id b, uint32_t n = 1) { return pure(spirv::OpLogicalOr, bools(n), {a, b}); }
    Id bits_of(Id v, uint32_t n = 4) { return bitcast(uints(n), floats(n), v); }
    Id from_bits(Id v, uint32_t n = 4) { return bitcast(floats(n), uints(n), v); }

    // The comparison of a condition code (bits: less, equal, greater) of four floats with 0. A NaN is not equal to 0.
    Id meets(Id v, uint32_t condition);

    // ---- blocks
    Id new_block() { const Id b = new_id(); label(b); return b; }
    void label(Id b) { op(spirv::OpLabel, {b}); }
    void go(Id b) { op(spirv::OpBranch, {b}); }
    void fork(Id condition, Id yes, Id no, Id meet) { op(spirv::OpSelectionMerge, {meet, 0}); op(spirv::OpBranchConditional, {condition, yes, no}); }

    // Functions are written into `code`, one after the other, and put aside; then main() begins, whose first block is a new one because what was worked out in a function is
    // not known outside it.
    void begin_function(Id id) { op(spirv::OpFunction, {t_void(), id, 0, type(spirv::OpTypeFunction, {t_void()})}); label(new_id()); }
    void end_function() { op(spirv::OpFunctionEnd, {}); functions.insert(functions.end(), code.begin(), code.end()); code.clear(); }
    void call(Id function) { op_id(spirv::OpFunctionCall, t_void(), {function}); }
    void begin_main() { const Id b = new_id(); go(b); label(b); }

private:
    Id same(Id type, Id scalar, uint32_t n) { return n == 1 ? scalar : constant(spirv::OpConstantComposite, type, Words(n, scalar)); }
};

// A uniform buffer whose members are vec4s, uvec4s or arrays of them, and textures with their samplers: declared when they are first used, numbered at the end.
struct Member { uint32_t offset = 0, count = 0; bool whole_numbers = false; };        // count: of vec4s; 0 for one that is no array
class Resources {
public:
    Resources(Writer& writer, d3d11x::TranslatedShader& shader) : w_(writer), shader_(shader) {}
    void uniforms(std::initializer_list<Member> members, uint32_t bytes);
    Id uniform(uint32_t member, Id index = 0);        // four floats, or words
    Id texel(uint32_t unit, uint32_t texture_class, uint32_t op, Id coordinate, Id reference, uint32_t operands, const spirv::Module::Words& arguments);      // the instruction's result
    void number_them();                               // after the last use: bindings from 0 on, the buffer, the textures, the samplers

private:
    struct Unit { Id texture = 0, sampler = 0, image_type = 0; uint32_t texture_class = 0; };
    Writer& w_;
    d3d11x::TranslatedShader& shader_;
    std::vector<Member> members_;
    uint32_t bytes_ = 0;
    Id block_ = 0;
    std::map<uint32_t, Unit> units_;
};

}  // namespace nue::legacy::ps3::rsx::shaders
