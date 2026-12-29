// A vertex shader that is being written. Values of 1 to 4 floats, conditions and integers have operators, so that the chip's formulas read like formulas in the files that
// write them. All of it is one block of straight code: no branches, no variables, and an expression that was written before is the same value again.
#pragma once
#include "spirv/module.hpp"

#include "nue_legacy/d3d11x/spirv.hpp"

#include <array>
#include <initializer_list>
#include <map>

namespace nue::legacy::xbox::gfx::vtx {

class Code;

struct Val {                                                        // floats
    Code* code = nullptr;
    spv::Id id = 0;
    uint32_t size = 0;
    Val operator[](uint32_t component) const;
};
struct Int {                                                        // 32-bit integers, signed
    Code* code = nullptr;
    spv::Id id = 0;
    uint32_t size = 0;
};
struct Cond {
    Code* code = nullptr;
    spv::Id id = 0;
    uint32_t size = 0;
};
using Four = std::array<Val, 4>;                                    // a register by components, each of its own origin

class Code {
public:
    // `rows` of the constant buffer; `attributes` that come with each vertex: the others are read from the constants.
    Code(uint32_t rows, uint32_t attributes);
    Code(const Code&) = delete;
    Code& operator=(const Code&) = delete;

    Val number(float v, uint32_t size = 1);
    Val numbers(float x, float y, float z, float w);
    Val bits(uint32_t v);                                           // a float by its bits: infinities, the largest number
    Int integer(int32_t v, uint32_t size = 1);

    Val row(uint32_t n);
    Val row(Int n);                                                 // the caller keeps it below the buffer's end
    Val attribute(uint32_t n);                                      // an input, or its row of the constants

    // The outputs. Each is written once.
    void position(Val v);
    void point_size(Val v);
    void output(uint32_t location, Val v);
    nue::d3d11x::TranslatedShader finish();

    // ---- what the operators below are made of
    spv::Id type(uint32_t size) { return m_.t_vec(m_.t_float(), size); }
    spv::Id int_type(uint32_t size) { return m_.t_vec(m_.t_int(), size); }
    spv::Id cond_type(uint32_t size) { return m_.t_vec(m_.t_bool(), size); }
    spv::Module& module() { return m_; }

private:
    spv::Id splat(uint32_t constant_type, spv::Id scalar, uint32_t size);
    void store(spv::Id variable, Val v);

    spv::Module m_;
    uint32_t rows_, attributes_;
    spv::Id buffer_ = 0;
    std::map<uint32_t, spv::Id> inputs_;                            // attribute number: its variable
    nue::d3d11x::TranslatedShader made_;
};

Val join(std::initializer_list<Val> scalars);
Val join(const Four& scalars);
Val pick(Val v, std::initializer_list<uint32_t> components);
Val spread(Val scalar, uint32_t size);
Four parts(Val v);                                                  // of a vec4

// A scalar meets a vector as if every component of it were the scalar.
Val operator+(Val a, Val b);
Val operator-(Val a, Val b);
Val operator*(Val a, Val b);
Val operator/(Val a, Val b);
Val operator-(Val a);
Val operator+(Val a, float b);
Val operator-(Val a, float b);
Val operator*(Val a, float b);

Cond operator<(Val a, Val b);                                       // false when one is not a number, as with the next three
Cond operator>(Val a, Val b);
Cond operator>=(Val a, Val b);
Cond operator==(Val a, Val b);
Cond operator<(Val a, float b);
Cond operator>(Val a, float b);
Cond operator>=(Val a, float b);
Cond operator==(Val a, float b);
Cond operator|(Cond a, Cond b);
Cond operator&(Cond a, Cond b);
Cond operator!(Cond a);
Cond is_nan(Val a);
Cond is_infinite(Val a);
Val select(Cond c, Val yes, Val no);
Int select(Cond c, Int yes, Int no);

Val absolute(Val a);
Val round_down(Val a);
Val cut(Val a);                                                     // towards zero
Val power_of_two(Val a);
Val logarithm(Val a);                                               // to the base 2, of a positive number
Val square_root(Val a);
Val inverse_root(Val a);                                            // of a positive number
Val least(Val a, Val b);                                            // the other one when one is not a number, as with the next
Val greatest(Val a, Val b);
Val dot(Val a, Val b);                                              // the plain sum of products

Int bits_of(Val a);
Val float_of_bits(Int a);
Int to_integer(Val a);                                              // of a number inside the range
Val to_float(Int a);
Int operator+(Int a, Int b);
Int operator&(Int a, Int b);
Int operator|(Int a, Int b);
Int operator^(Int a, Int b);
Int shift_left(Int a, uint32_t by);
Int shift_right(Int a, uint32_t by);                                // keeps the sign
Cond operator<(Int a, Int b);
Cond operator>=(Int a, Int b);
Cond operator==(Int a, Int b);

}  // namespace nue::legacy::xbox::gfx::vtx
