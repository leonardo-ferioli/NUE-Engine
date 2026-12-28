// A module after it was read: ids, types, constants, variables, and functions cut into blocks. read() makes it, check() says whether it is one that a driver may be
// given, and run/ executes it.
//
// Values. Every value is a row of 32-bit words: a float its bits, a bool 0 or 1, a vector its components, a matrix its columns, an array or struct its parts one after
// the other. A pointer is three words: the number of an object of the running machine, where in it (in words; in bytes for buffers), and, inside a matrix of a buffer,
// how that lies there (layout_word). An image or a sampler is two: the number of its variable, and which one of an array it is; a sampled image is both.
#pragma once
#include "nue_legacy/spirv_kit/module.hpp"

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nue::legacy::spirv::detail {

inline constexpr uint32_t kNone = 0xffffffffu;
inline constexpr uint32_t kRowMajor = 0x80000000u;            // of a pointer's third word; the rest of it is the matrix stride

struct Fault { uint32_t word; std::string text; };            // thrown by everything here; evaluate.cpp makes the message of it
[[noreturn]] void fail(uint32_t word, const std::string& text);

struct Instruction {
    uint32_t at = 0, op = 0;                                  // where its first word is; Opcode
    Id type = 0, result = 0;
    std::span<const uint32_t> args;                           // the words after those two
};
[[noreturn]] void fail(const Instruction& in, const std::string& text);    // with the instruction's name in front

struct Decorations {                                          // of an id, or of a member of a struct
    uint32_t location = kNone, component = kNone, index = 0, binding = kNone, set = kNone, builtin = kNone, offset = kNone, array_stride = 0, matrix_stride = 0;
    bool block = false, buffer_block = false, row_major = false, col_major = false, flat = false, non_writable = false, non_readable = false;
    uint32_t layout_word() const { return matrix_stride | (row_major ? kRowMajor : 0); }
};

enum class Kind : uint8_t { Void, Bool, Int, Float, Vector, Matrix, Image, Sampler, SampledImage, Array, RuntimeArray, Struct, Pointer, Function };
struct Type {
    Id id = 0;
    Kind kind = Kind::Void;
    bool is_signed = false;
    uint32_t count = 0;                                       // components, columns, elements
    Id element = 0;                                           // component, column, element, what a pointer points to, what an image returns, what a function returns
    uint32_t storage = 0;                                     // of a pointer
    uint32_t words = 0;                                       // of a value
    std::vector<Id> members;                                  // of a struct; parameters of a function
    std::vector<uint32_t> starts;                             // the first word of each member
    std::vector<Decorations> member_decorations;
    uint32_t array_stride = 0;
    bool block = false, buffer_block = false;
    uint32_t dim = 0, depth = 0, sampled = 0, format = 0;     // images
    bool arrayed = false, multisampled = false;
    bool endless = false, opaque = false;                     // an array without a length is in it; it is an image or a sampler, or an array of them
    uint32_t nested = 0;                                      // how many arrays and structs lie in one another
};

enum class What : uint8_t { Nothing, Type, Constant, Global, Value, Label, Routine, Import, Text };
struct IdInfo {
    What what = What::Nothing;
    uint32_t at = 0;                                          // the word of the instruction that makes it
    Id type = 0;
    uint32_t slot = 0;                                        // type: number in `types`. Constant, global: first word in `constants`. Value: first word in the frame. Label: number of the block
    uint32_t routine = kNone;                                 // the function it belongs to; the number of the function itself
};

struct Leaf {                                                 // a piece of an Input or Output variable that has one location or is one built-in variable
    uint32_t builtin = kNone, location = kNone, component = 0, index = 0;
    uint32_t first = 0, count = 0;                            // words in the variable
    Kind kind = Kind::Float;
    uint32_t at = 0;
};
struct Variable {
    Id id = 0, type = 0;                                      // of what it holds
    uint32_t at = 0, storage = 0, binding = kNone, set = kNone;
    Id initializer = 0;
    bool read_only = false;
    std::vector<Leaf> leaves;
};

struct Block {
    Id label = 0;
    uint32_t at = 0, first = 0, last = 0;                     // instructions in Routine::code; `last` ends the block
    Id merge = 0, proceed = 0;                                // OpSelectionMerge, OpLoopMerge and its continue target
    std::vector<uint32_t> next;                               // blocks it can go to
};
struct Routine {
    Id id = 0, type = 0, returns = 0;
    uint32_t at = 0, words = 0;                               // `words`: of a frame
    std::vector<Id> parameters;
    std::vector<Instruction> code;
    std::vector<Block> blocks;
    std::vector<uint32_t> variables;                          // OpVariable instructions in `code`
    std::vector<uint32_t> calls;                              // OpFunctionCall instructions in `code`
};

struct Program {
    std::vector<uint32_t> words;
    uint32_t version = 0;
    std::vector<IdInfo> ids;
    std::deque<Type> types;                                   // a deque: references stay where they are
    std::vector<uint32_t> constants;                          // the words of constants and of the pointers to global variables
    std::vector<Variable> variables;                          // object n of a machine is variable n
    std::vector<Routine> routines;
    std::unordered_map<Id, std::string> names;
    std::unordered_map<Id, Decorations> decorations;
    std::map<std::pair<Id, uint32_t>, Decorations> member_decorations;
    std::set<uint32_t> capabilities;
    std::set<std::string> extensions;
    Id glsl = 0;                                              // the import of GLSL.std.450
    uint32_t model = kNone;                                   // ExecutionModel
    uint32_t entry = kNone;                                   // number in `routines`
    uint32_t entry_at = 0;
    Id entry_id = 0;
    std::vector<Id> interface;
    std::map<uint32_t, std::vector<uint32_t>> modes;          // execution modes with their numbers

    bool is(Id id, What what) const { return id < ids.size() && ids[id].what == what; }
    const Type& type(Id id) const { return types[ids[id].slot]; }
    const Type& type_of(Id value) const { return type(ids[value].type); }
    const Decorations& decoration(Id id) const;
    bool holds_value(Id id) const { return is(id, What::Constant) || is(id, What::Global) || is(id, What::Value); }
    const Variable* variable(Id id) const;                    // nullptr: no global variable
    uint32_t constant_word(Id id) const { return constants[ids[id].slot]; }

    std::string show(Id id) const;                            // "%12", with its name when it has one
    std::string describe(Id type) const;                      // "vec4 of float"
};

inline bool is_scalar(const Type& t) { return t.kind == Kind::Bool || t.kind == Kind::Int || t.kind == Kind::Float; }
inline bool is_opaque(const Type& t) { return t.kind == Kind::Image || t.kind == Kind::Sampler || t.kind == Kind::SampledImage; }
// Kind of the numbers of a scalar or vector and how many they are; Void for everything else.
struct Numbers { Kind kind = Kind::Void; uint32_t count = 0; bool is_signed = false; };
Numbers numbers(const Program& p, Id type);
uint32_t image_coordinates(const Type& image);                // without the layer
// How many images, samplers or buffers a type is.
uint32_t opaque_count(const Program& p, const Type& t);

// Calls f(word of the value, byte of the buffer) for every scalar of a type that lies in a buffer at `at`.
template <class F>
void lay_out(const Program& p, const Type& t, uint64_t at, uint32_t layout, uint32_t& word, F&& f) {
    const uint32_t stride = layout & ~kRowMajor;
    const bool row_major = layout & kRowMajor;
    switch (t.kind) {
        case Kind::Vector:
            for (uint32_t i = 0; i < t.count; ++i) f(word++, at + uint64_t(i) * (row_major ? stride : 4));
            break;
        case Kind::Matrix:
            for (uint32_t c = 0; c < t.count; ++c) {
                const uint32_t rows = p.type(t.element).count;
                for (uint32_t r = 0; r < rows; ++r) f(word++, at + (row_major ? uint64_t(r) * stride + 4 * c : uint64_t(c) * stride + 4 * r));
            }
            break;
        case Kind::Array:
            for (uint32_t i = 0; i < t.count; ++i) lay_out(p, p.type(t.element), at + uint64_t(i) * t.array_stride, layout, word, f);
            break;
        case Kind::Struct:
            for (size_t i = 0; i < t.members.size(); ++i) lay_out(p, p.type(t.members[i]), at + t.member_decorations[i].offset, t.member_decorations[i].layout_word(), word, f);
            break;
        default: f(word++, at); break;
    }
}

std::unique_ptr<Program> read(std::span<const uint32_t> words);
void check(const Program& program);

}  // namespace nue::legacy::spirv::detail
