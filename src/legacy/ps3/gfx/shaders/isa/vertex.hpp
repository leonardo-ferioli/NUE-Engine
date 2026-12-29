// One vertex instruction of the RSX: 128 bits with two operations, one of the vector unit and one of the scalar unit, that run side by side.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::ps3::rsx::shaders::vertex {

using Words = std::array<uint32_t, 4>;
using Swizzle = std::array<uint8_t, 4>;

enum class Vector : uint8_t {
    NOP, MOV, MUL, ADD, MAD, DP3, DPH, DP4, DST, MIN, MAX, SLT, SGE, ARL, FRC, FLR, SEQ, SFL, SGT, SLE, SNE, STR, SSG, ARR, ARA, TXL,
};
enum class Scalar : uint8_t { NOP, MOV, RCP, RCC, RSQ, EXP, LOG, LIT, BRA, BRI, CAL, CLI, RET, LG2, EX2, SIN, COS, BRB, CLB, PSH, POP };
inline constexpr uint32_t kVectorOps = 26, kScalarOps = 21;
const char* name(Vector op);                          // null: there is none with this number
const char* name(Scalar op);

enum class Kind : uint8_t { None, Temp, Input, Constant };
struct Source {
    Kind kind = Kind::None;
    uint8_t temp = 0;
    Swizzle swizzle{0, 1, 2, 3};
    bool negate = false, absolute = false;
};

inline constexpr uint8_t kNoTemp = 63, kNoOutput = 31;
inline constexpr uint32_t kSlots = 512, kConstants = 468;
struct Instruction {
    Vector vector = Vector::NOP;
    Scalar scalar = Scalar::NOP;
    std::array<Source, 3> source;                     // the scalar unit reads the third
    uint8_t input = 0;                                // one attribute and one constant for the whole instruction
    uint16_t constant = 0;
    bool input_indexed = false, constant_indexed = false;
    uint8_t address_register = 0, address_component = 0;

    uint8_t condition = 7;                            // bits: less, equal, greater
    bool tests = false, updates = false;
    Swizzle condition_swizzle{0, 1, 2, 3};
    uint8_t condition_register = 0;

    uint8_t vector_temp = kNoTemp, scalar_temp = kNoTemp, output = kNoOutput;
    bool output_from_vector = false;                  // which unit the output register belongs to
    uint8_t vector_mask = 0, scalar_mask = 0;         // bit 0: x
    bool saturate = false, end = false;

    uint16_t target = 0;                              // of branches and calls: a slot
    uint8_t boolean = 0;                              // BRB, CLB: which bit of 0x1FF8
    bool boolean_sense = false;                       // and the value that it takes to go
    uint8_t texture = 0;                              // TXL
};
Instruction decode(const Words& words);

uint32_t sources_read(Vector op);                     // bit n: source n
bool reads_source(Scalar op);
enum class Flow : uint8_t { None, Jump, ComputedJump, Call, Return };
Flow flow(const Instruction& in);
bool is_conditional(const Instruction& in);           // of one with a flow: whether it may go on to the next slot
bool never_taken(const Instruction& in);

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
