// Words -> Program. The reader goes through the module once, in the order in which it is written, and refuses what cannot be read: a header that is none, an
// instruction that its words do not fit, an id out of bounds, used before it exists or made twice, a type of numbers with another width than 32 bits, a function
// whose blocks do not end. What fits together and what does not is check()'s business.
#pragma once
#include "isa/opcodes.hpp"
#include "load/program.hpp"

namespace nue::legacy::spirv::detail {

bool stands_in_front(uint32_t op);        // of the functions: capabilities, names, types, constants

class Reader {
public:
    explicit Reader(Program& program) : p_(program) {}
    void read();

private:
    // read.cpp
    void header();
    void instruction(uint32_t at, uint32_t count);
    void check_ids(const Instruction& in);
    void check_order(const Instruction& in);
    // declarations.cpp
    bool declaration(const Instruction& in);
    void entry_point(const Instruction& in);
    void decorate(const Instruction& in, Decorations& d, std::span<const uint32_t> words);
    // types.cpp
    bool type(const Instruction& in);
    Type& new_type(const Instruction& in, Kind kind);
    void numbers_type(const Instruction& in, Kind kind);
    void vector_type(const Instruction& in);
    void image_type(const Instruction& in);
    void array_type(const Instruction& in);
    void struct_type(const Instruction& in);
    void pointer_type(const Instruction& in);
    void function_type(const Instruction& in);
    const Type& known_type(const Instruction& in, Id id);
    // constants.cpp
    bool constant(const Instruction& in);
    void composite(const Instruction& in);
    void global_variable(const Instruction& in);
    // functions.cpp
    void function(const Instruction& in);
    void in_function(const Instruction& in);
    void end_function(const Instruction& in);
    void local_value(const Instruction& in);

    IdInfo& define(const Instruction& in, Id id, What what);
    [[noreturn]] void refuse(const Instruction& in, const std::string& text) { fail(in, text); }

    Program& p_;
    std::vector<isa::Piece> pieces_;
    uint32_t section_ = 0;
    Routine* routine_ = nullptr;          // the function that is being read
    bool in_block_ = false;
    std::map<std::vector<uint32_t>, Id> seen_types_;
};

}  // namespace nue::legacy::spirv::detail
