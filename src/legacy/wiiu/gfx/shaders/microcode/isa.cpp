// Names and operand counts of the instructions.
#include "shaders/microcode/isa.hpp"

#include <array>

namespace nue::legacy::wiiu::latte::microcode {

static constexpr std::array<AluInfo, 128> kOp2 = [] {
    std::array<AluInfo, 128> t{};
#define NUE_R700_OP2(number, name, operands, unit) t[number] = AluInfo{#name, operands, Unit::unit};
#include "shaders/third_party/mesa/r700_alu.inc"
    return t;
}();
static constexpr std::array<AluInfo, 32> kOp3 = [] {
    std::array<AluInfo, 32> t{};
#define NUE_R700_OP3(number, name, operands, unit) t[number] = AluInfo{#name, operands, Unit::unit};
#include "shaders/third_party/mesa/r700_alu.inc"
    return t;
}();

const AluInfo* alu_info(bool three_operands, uint32_t number) {
    if (number >= (three_operands ? kOp3.size() : kOp2.size())) return nullptr;
    const AluInfo& i = three_operands ? kOp3[number] : kOp2[number];
    return i.name ? &i : nullptr;
}

const char* cf_name(uint32_t number) {
    static constexpr const char* kNames[] = {
        "NOP", "TEX", "VTX", "VTX_TC", "LOOP_START", "LOOP_END", "LOOP_START_DX10", "LOOP_START_NO_AL", "LOOP_CONTINUE", "LOOP_BREAK", "JUMP", "PUSH", "PUSH_ELSE", "ELSE", "POP",
        "POP_JUMP", "POP_PUSH", "POP_PUSH_ELSE", "CALL", "CALL_FS", "RETURN", "EMIT_VERTEX", "EMIT_CUT_VERTEX", "CUT_VERTEX", "KILL", "END_PROGRAM", "WAIT_ACK", "TEX_ACK", "VTX_ACK",
        "VTX_TC_ACK",
    };
    return number < std::size(kNames) ? kNames[number] : nullptr;
}

const char* memory_name(uint32_t number) {
    switch (number) {
        case mem::STREAM0: return "MEM_STREAM0";
        case mem::STREAM1: return "MEM_STREAM1";
        case mem::STREAM2: return "MEM_STREAM2";
        case mem::STREAM3: return "MEM_STREAM3";
        case mem::SCRATCH: return "MEM_SCRATCH";
        case mem::REDUCTION: return "MEM_REDUCTION";
        case mem::RING: return "MEM_RING";
        case mem::EXPORT: return "EXPORT";
        case mem::EXPORT_DONE: return "EXPORT_DONE";
        case mem::MEM_EXPORT: return "MEM_EXPORT";
        default: return nullptr;
    }
}

const char* clause_name(uint32_t number) {
    switch (number) {
        case clause::ALU: return "ALU";
        case clause::PUSH_BEFORE: return "ALU_PUSH_BEFORE";
        case clause::POP_AFTER: return "ALU_POP_AFTER";
        case clause::POP2_AFTER: return "ALU_POP2_AFTER";
        case clause::CONTINUE: return "ALU_CONTINUE";
        case clause::BREAK: return "ALU_BREAK";
        case clause::ELSE_AFTER: return "ALU_ELSE_AFTER";
        default: return nullptr;
    }
}

const char* texture_name(uint32_t number) {
    static constexpr const char* kNames[32] = {
        "VTX_FETCH", "VTX_SEMANTIC", "MEM", "LD", "GET_TEXTURE_RESINFO", "GET_NUMBER_OF_SAMPLES", "GET_COMP_TEX_LOD", "GET_GRADIENTS_H", "GET_GRADIENTS_V", "GET_LERP",
        "KEEP_GRADIENTS", "SET_GRADIENTS_H", "SET_GRADIENTS_V", "PASS", "SET_CUBEMAP_INDEX", "FETCH4",
        "SAMPLE", "SAMPLE_L", "SAMPLE_LB", "SAMPLE_LZ", "SAMPLE_G", "SAMPLE_G_L", "SAMPLE_G_LB", "SAMPLE_G_LZ",
        "SAMPLE_C", "SAMPLE_C_L", "SAMPLE_C_LB", "SAMPLE_C_LZ", "SAMPLE_C_G", "SAMPLE_C_G_L", "SAMPLE_C_G_LB", "SAMPLE_C_G_LZ",
    };
    return kNames[number & 31];
}

}  // namespace nue::legacy::wiiu::latte::microcode
