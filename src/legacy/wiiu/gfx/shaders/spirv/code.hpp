// The writer of the translated program: SPIR-V in the shape that this translator needs. Every value of the console is 32 bits without a type, so that values are uints here and
// become floats, ints and booleans where an operation wants them.
#pragma once
#include "nue_legacy/spirv_kit/module.hpp"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace nue::legacy::wiiu::latte::translation {
using namespace nue::legacy::spirv;

struct Unsupported { std::string what; };
[[noreturn]] void stop(const char* format, ...);           // "translation stops here": the text becomes Translated::error

// A variable of the program. What was stored or loaded last in the current block is known without a load.
struct Cell {
    Id type = 0, variable = 0, initial = 0;
    Id value = 0;
    uint32_t block = 0;                                    // the block that `value` belongs to
};

class Code {
public:
    using Words = Module::Words;
    Module m;

    // ---- types
    Id t_u = 0, t_f = 0, t_i = 0, t_b = 0;
    Code();
    Id vec(Id scalar, uint32_t n) { return m.t_vec(scalar, n); }

    // ---- constants and changes of type
    Id u(uint32_t v) { return m.u32(v); }
    Id i(int32_t v) { return m.i32(v); }
    Id f(float v) { return m.f32(v); }
    Id truth(bool v) { return m.constant(v ? OpConstantTrue : OpConstantFalse, t_b, {}); }
    Id as_f(Id uint_value) { return m.bitcast(t_f, t_u, uint_value); }
    Id as_i(Id uint_value) { return m.bitcast(t_i, t_u, uint_value); }
    Id f_bits(Id float_value) { return m.bitcast(t_u, t_f, float_value); }
    Id i_bits(Id int_value) { return m.bitcast(t_u, t_i, int_value); }

    // ---- operations: the letter is the type of the result
    Id op_u(uint32_t op, Id a) { return m.pure(op, t_u, {a}); }
    Id op_u(uint32_t op, Id a, Id b) { return m.pure(op, t_u, {a, b}); }
    Id op_i(uint32_t op, Id a) { return m.pure(op, t_i, {a}); }
    Id op_i(uint32_t op, Id a, Id b) { return m.pure(op, t_i, {a, b}); }
    Id op_f(uint32_t op, Id a) { return m.pure(op, t_f, {a}); }
    Id op_f(uint32_t op, Id a, Id b) { return m.pure(op, t_f, {a, b}); }
    Id op_b(uint32_t op, Id a) { return m.pure(op, t_b, {a}); }
    Id op_b(uint32_t op, Id a, Id b) { return m.pure(op, t_b, {a, b}); }
    Id glsl_f(uint32_t fn, std::initializer_list<Id> a) { return m.ext(fn, t_f, Words(a)); }
    Id glsl_i(uint32_t fn, std::initializer_list<Id> a) { return m.ext(fn, t_i, Words(a)); }
    Id glsl_u(uint32_t fn, std::initializer_list<Id> a) { return m.ext(fn, t_u, Words(a)); }
    Id select(Id type, Id condition, Id yes, Id no) { return yes == no ? yes : m.pure(OpSelect, type, {condition, yes, no}); }
    Id select_u(Id condition, Id yes, Id no) { return select(t_u, condition, yes, no); }
    Id select_f(Id condition, Id yes, Id no) { return select(t_f, condition, yes, no); }
    Id select_b(Id condition, Id yes, Id no) { return select(t_b, condition, yes, no); }
    Id not_b(Id a) { return op_b(OpLogicalNot, a); }
    Id and_b(Id a, Id b) { return op_b(OpLogicalAnd, a, b); }
    Id or_b(Id a, Id b) { return op_b(OpLogicalOr, a, b); }
    Id add_u(Id a, uint32_t b) { return b ? op_u(OpIAdd, a, u(b)) : a; }
    Id field_u(Id word, uint32_t at, uint32_t count) { return m.pure(OpBitFieldUExtract, t_u, {word, u(at), u(count)}); }
    Id field_i(Id word, uint32_t at, uint32_t count) { return m.pure(OpBitFieldSExtract, t_i, {as_i(word), u(at), u(count)}); }

    // ---- variables
    Cell cell(Id type, Id initial) { Cell c; c.type = type; c.initial = initial; return c; }
    Id load(Cell& c);
    void store(Cell& c, Id v);
    Id pointer(Cell& c);                                   // makes the variable
    static void forget(Cell& c) { c.value = 0; }           // something else may have written it
    bool shared = false;                                   // variables are Private, for functions besides the main one. Set before the first is made

    // ---- blocks
    Id new_label() { return m.new_id(); }
    void label(Id id);                                     // starts a block; the one before must have ended, or it goes on in this one
    void branch(Id to);
    void branch_if(Id condition, Id yes, Id no, Id merge); // a choice whose ways meet in `merge`
    void leave_if(Id condition, Id to);                    // to a block that a loop leaves by or goes on with; the others continue here
    bool open() const { return open_; }                    // the current block has no end yet
    struct If { Id merge = 0, other = 0; };
    If begin_if(Id condition, bool two_ways = false);      // two_ways: begin_else() follows
    void begin_else(const If& at);
    void end_if(const If& at);
    void end_program();                                    // OpReturn
    void kill_pixel();                                     // OpKill: ends the block too

private:
    uint32_t block_ = 1;
    bool open_ = true;
};

}  // namespace nue::legacy::wiiu::latte::translation
