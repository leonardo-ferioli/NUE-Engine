// The instructions of the console's shaders (AMD R700) by number. The words are described in AMD's "R700-Family Instruction Set Architecture"; the arithmetic ones come from
// Mesa's table (third_party/mesa).
#pragma once
#include <cstdint>

namespace nue::legacy::wiiu::latte::microcode {

// Which of the five units of a group carry an instruction out.
enum class Unit : uint8_t {
    Any,          // the vector unit of the channel it writes, or the scalar one when that is taken
    Vector,       // x, y, z, w only
    Scalar,       // the fifth unit only
    Reduction,    // all four vector units work together, and the instruction stands in the group four times
};
struct AluInfo { const char* name = nullptr; uint8_t operands = 0; Unit unit = Unit::Any; };

namespace op2 {        // up to two operands
enum : uint16_t {
#define NUE_R700_OP2(number, name, operands, unit) name = number,
#include "shaders/third_party/mesa/r700_alu.inc"
};
}
namespace op3 {        // three operands
enum : uint16_t {
#define NUE_R700_OP3(number, name, operands, unit) name = number,
#include "shaders/third_party/mesa/r700_alu.inc"
};
}
const AluInfo* alu_info(bool three_operands, uint32_t number);       // null: no such instruction

namespace cf {         // control flow that is neither arithmetic nor an export
enum : uint8_t {
    NOP = 0x00, TEX = 0x01, VTX = 0x02, VTX_TC = 0x03, LOOP_START = 0x04, LOOP_END = 0x05, LOOP_START_DX10 = 0x06, LOOP_START_NO_AL = 0x07, LOOP_CONTINUE = 0x08,
    LOOP_BREAK = 0x09, JUMP = 0x0A, PUSH = 0x0B, PUSH_ELSE = 0x0C, ELSE = 0x0D, POP = 0x0E, POP_JUMP = 0x0F, POP_PUSH = 0x10, POP_PUSH_ELSE = 0x11, CALL = 0x12,
    CALL_FS = 0x13, RETURN = 0x14, EMIT_VERTEX = 0x15, EMIT_CUT_VERTEX = 0x16, CUT_VERTEX = 0x17, KILL = 0x18, END_PROGRAM = 0x19, WAIT_ACK = 0x1A, TEX_ACK = 0x1B,
    VTX_ACK = 0x1C, VTX_TC_ACK = 0x1D,
};
}
namespace mem {        // exports and writes to memory
enum : uint8_t {
    STREAM0 = 0x20, STREAM1 = 0x21, STREAM2 = 0x22, STREAM3 = 0x23, SCRATCH = 0x24, REDUCTION = 0x25, RING = 0x26, EXPORT = 0x27, EXPORT_DONE = 0x28, MEM_EXPORT = 0x3A,
};
}
namespace clause {     // clauses of arithmetic, and what happens around them
enum : uint8_t { ALU = 0x8, PUSH_BEFORE = 0x9, POP_AFTER = 0xA, POP2_AFTER = 0xB, EXTENDED = 0xC, CONTINUE = 0xD, BREAK = 0xE, ELSE_AFTER = 0xF };
}
namespace tex {
enum : uint8_t {
    VTX_FETCH = 0, VTX_SEMANTIC = 1, MEM = 2, LD = 3, GET_TEXTURE_RESINFO = 4, GET_NUMBER_OF_SAMPLES = 5, GET_COMP_TEX_LOD = 6, GET_GRADIENTS_H = 7, GET_GRADIENTS_V = 8,
    GET_LERP = 9, KEEP_GRADIENTS = 10, SET_GRADIENTS_H = 11, SET_GRADIENTS_V = 12, PASS = 13, SET_CUBEMAP_INDEX = 14, FETCH4 = 15,
    SAMPLE = 16,       // and its fifteen variants: + 1 L, + 2 LB, + 3 LZ; + 4 with the gradients that were set; + 8 comparing
};
}
const char* cf_name(uint32_t number);          // null: no such instruction
const char* memory_name(uint32_t number);
const char* clause_name(uint32_t number);
const char* texture_name(uint32_t number);     // all 32 have one

// Operands that are not registers.
namespace source {
enum : uint16_t {
    KCACHE0 = 128, KCACHE1 = 160, KCACHE_END = 192,        // windows of uniform blocks
    ONE_DOUBLE_LOW = 244, ONE_DOUBLE_HIGH = 245, HALF_DOUBLE_LOW = 246, HALF_DOUBLE_HIGH = 247,
    ZERO = 248, ONE = 249, ONE_INT = 250, MINUS_ONE_INT = 251, HALF = 252, LITERAL = 253,
    PV = 254, PS = 255,                                    // results of the group before: vector units by channel, scalar unit
    FILE = 256,                                            // the 256 uniform registers
};
}
constexpr uint32_t kFirstTemporary = 124;                  // registers 124 to 127 last for one clause and cannot be indexed

// The bits of a word.
constexpr uint32_t bits(uint32_t word, uint32_t at, uint32_t count) { return word >> at & (count >= 32 ? 0xFFFFFFFFu : (1u << count) - 1); }
constexpr int32_t signed_bits(uint32_t word, uint32_t at, uint32_t count) { return int32_t(word << (32 - at - count)) >> (32 - count); }

}  // namespace nue::legacy::wiiu::latte::microcode
