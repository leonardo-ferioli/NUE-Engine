// Puts a SPIR-V module together: each word goes to the section where the specification wants it, and a type or a constant is declared once however often it is asked for. Only the instructions that the pixel
// programs need have a name here. Their numbers are those of the specification; test_spirv.cpp compares them with the header of Khronos.
#pragma once

#include <cstdint>
#include <initializer_list>
#include <map>
#include <string_view>
#include <vector>

namespace nue::legacy::raster::spirv {

using Id = uint32_t;
using Words = std::vector<uint32_t>;

enum class Code : uint16_t {
    name = 5, member_name = 6, ext_inst_import = 11, ext_inst = 12, memory_model = 14, entry_point = 15, execution_mode = 16, capability = 17,
    type_void = 19, type_bool = 20, type_int = 21, type_float = 22, type_vector = 23, type_image = 25, type_sampler = 26, type_sampled_image = 27, type_array = 28, type_struct = 30, type_pointer = 32, type_function = 33,
    constant = 43, constant_composite = 44, function = 54, function_end = 56, variable = 59, load = 61, store = 62, access_chain = 65, decorate = 71, member_decorate = 72,
    vector_shuffle = 79, composite_construct = 80, composite_extract = 81, sampled_image = 86, image_sample_implicit_lod = 87, image_sample_explicit_lod = 88, image_fetch = 95,
    convert_f_to_u = 109, convert_f_to_s = 110, convert_u_to_f = 112, f_negate = 127, f_add = 129, f_sub = 131, f_mul = 133, f_div = 136, dot = 148, all = 155, logical_or = 166, logical_and = 167, select = 169,
    u_less_than = 176, s_less_than = 177, s_greater_than_equal = 175, f_ord_equal = 180, f_unord_not_equal = 183, f_ord_less_than = 184, f_ord_less_than_equal = 188,
    shift_right_logical = 194, shift_right_arithmetic = 195, shift_left_logical = 196, bitwise_or = 197, bitwise_xor = 198, bitwise_and = 199,
    selection_merge = 247, label = 248, branch = 249, branch_conditional = 250, kill = 252, return_void = 253
};

// Of the instruction set "GLSL.std.450".
enum class Function : uint32_t { round_even = 2, absolute = 4, floor = 8, exp2 = 29, log2 = 30, sqrt = 31, s_min = 39, s_max = 42, n_min = 79, n_max = 80 };

enum class Storage : uint32_t { uniform_constant = 0, input = 1, uniform = 2, output = 3 };
enum class Decoration : uint32_t { block = 2, array_stride = 6, built_in = 11, location = 30, binding = 33, descriptor_set = 34, offset = 35 };
enum class BuiltIn : uint32_t { position = 0, point_size = 1, frag_coord = 15, frag_depth = 22 };
enum class Model : uint32_t { vertex = 0, pixel = 4 };
enum class Mode : uint32_t { origin_upper_left = 7, depth_replacing = 12 };

inline constexpr uint32_t kMagic = 0x07230203, kVersion = 0x00010000, kImageOperandLod = 2;

class Writer {
public:
    Writer();

    Id id() { return next_++; }

    // Declared the first time and the same afterwards.
    Id type(Code code, std::initializer_list<uint32_t> operands) { return declared(code, 0, operands.begin(), operands.size()); }
    Id type_float() { return type(Code::type_float, {32}); }
    Id type_floats(uint32_t count) { return count == 1 ? type_float() : type(Code::type_vector, {type_float(), count}); }
    Id type_bools(uint32_t count) { return count == 1 ? type(Code::type_bool, {}) : type(Code::type_vector, {type(Code::type_bool, {}), count}); }
    Id type_uints(uint32_t count) { return count == 1 ? type(Code::type_int, {32, 0}) : type(Code::type_vector, {type(Code::type_int, {32, 0}), count}); }
    Id type_ints(uint32_t count) { return count == 1 ? type(Code::type_int, {32, 1}) : type(Code::type_vector, {type(Code::type_int, {32, 1}), count}); }
    Id type_pointer(Storage storage, Id to) { return type(Code::type_pointer, {uint32_t(storage), to}); }
    Id real(float v);
    Id reals(float x, float y, float z, float w);
    Id reals(float all, uint32_t count);                       // the same in every lane
    Id uint_value(uint32_t v);
    Id uint_values(uint32_t v, uint32_t count);
    Id int_value(int32_t v);

    // A variable of the module. It becomes part of the interface when it is an input or an output.
    Id variable(Storage storage, Id type, std::string_view name);
    Id built_in(Storage storage, Id type, BuiltIn what, std::string_view name);
    Id located(Storage storage, Id type, uint32_t location, std::string_view name);
    // struct { vec4 name[count]; } at a binding of set 0. block_vector(block, n) loads one of them.
    Id block(uint32_t binding, uint32_t count, std::string_view name);
    Id block_vector(Id block, uint32_t index);

    void name(Id what, std::string_view text);
    void decorate(Id what, Decoration decoration, std::initializer_list<uint32_t> operands = {});

    // The body of the one function.
    Id value(Code code, Id type, std::initializer_list<uint32_t> operands);
    Id value(Code code, Id type, const std::vector<uint32_t>& operands);
    Id call(Function function, Id type, std::initializer_list<uint32_t> operands);
    void act(Code code, std::initializer_list<uint32_t> operands);
    Id load(Id type, Id pointer) { return value(Code::load, type, {pointer}); }
    void store(Id pointer, Id what) { act(Code::store, {pointer, what}); }

    // Closes the function with a return, and gives the whole module. The entry point is called main.
    Words finish(Model model, std::initializer_list<Mode> modes);

private:
    Id declared(Code code, Id type, const uint32_t* operands, size_t count);
    static void put(Words& to, Code code, const uint32_t* operands, size_t count);
    static void put_text(Words& to, Code code, std::initializer_list<uint32_t> first, std::string_view text, const std::vector<uint32_t>& last = {});

    Id next_ = 1;
    Id functions_ = 0;                                         // the imported instruction set
    std::map<Words, Id> known_;
    std::vector<Id> interface_;
    Words names_, decorations_, globals_, body_;
};

}  // namespace nue::legacy::raster::spirv
