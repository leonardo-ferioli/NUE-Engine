// One vertex program -> SPIR-V. Its registers are variables of the module, its subroutines functions; main() fetches the attributes, calls the program and hands on what is
// in the output registers.
#pragma once
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/emit/maths.hpp"
#include "shaders/emit/writer.hpp"
#include "shaders/vertex/flow.hpp"

#include <array>
#include <map>

namespace nue::legacy::ps3::rsx::shaders::vertex {

class Translator {
public:
    Translator(const VertexKey& key, d3d11x::TranslatedShader& shader) : key_(key), shader_(shader), resources_(w_, shader) {}
    void run();

private:
    // flow (control.cpp)
    void routine(const Body& body, Id function);
    bool body(const Body& body, Id merge, Id proceed);                    // merge, proceed: of the loop around it. False: nothing goes on behind it
    void dispatcher(const std::vector<uint32_t>& stretches, Id function);
    Id stretch(uint32_t from, const std::vector<uint32_t>& stretches);    // its operations; the slot that comes next
    Id taken(const Instruction& in);                                      // one bool: whether its branch goes; 0 when it always does

    // operands (operands.cpp)
    Id source(const Instruction& in, uint32_t n);
    Id attribute(const Instruction& in);
    Id constant_of(const Instruction& in);
    Id address(const Instruction& in, int32_t offset);                    // an int: the address register's component plus the offset
    Id condition(const Instruction& in);                                  // four bools
    void write(const Instruction& in, Id value, bool vector, Id pass);     // pass: condition(in) from before the instruction, or 0
    void write_masked(Id variable, Id type, Id value, uint32_t mask, Id pass);
    Id temp(uint32_t n), output(uint32_t n), address_register(uint32_t n), condition_register(uint32_t n);

    // operations (operations.cpp)
    void operate(const Instruction& in);                                  // both units; branches are not its business
    Id vector_unit(const Instruction& in);
    Id scalar_unit(const Instruction& in);
    void address_unit(const Instruction& in, Id pass);                    // ARL, ARR, ARA
    void address_stack(const Instruction& in, Id pass);                   // PSH, POP
    Id lookup(const Instruction& in);                                     // TXL

    // around the program (interface.cpp)
    void fetch_attributes();
    Id fetch(uint32_t n);
    Id decode_attribute(Id words, uint32_t format);
    void hand_on();

    enum Field : uint32_t { Constants, Attributes, PositionScale, PositionOffset, ClipScale, ClipOffset, TextureScale, Singles };

    const VertexKey& key_;
    d3d11x::TranslatedShader& shader_;
    Writer w_;
    Resources resources_;
    Program program_;
    std::map<uint32_t, Id> functions_;                                    // by slot
    std::map<uint32_t, Id> temps_, outputs_;
    std::array<Id, 2> address_{}, condition_{};
    std::array<Id, 16> attributes_{};                                     // or, when a program chooses among them, all in one array
    Id attribute_array_ = 0;
    Id return_stack_ = 0, return_depth_ = 0, address_stack_ = 0, address_depth_ = 0, next_ = 0;
    static constexpr uint32_t kStack = 8;
};

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
