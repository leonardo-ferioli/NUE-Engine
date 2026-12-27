// The pieces of an instruction's text that format.cpp and format_v6.cpp share.
#pragma once
#include "a32/instr.hpp"

#include <fmt/format.h>

namespace nue::legacy::arm::tool::a32 {

struct Text {
    std::string name;                   // before the condition
    std::string type;                   // after it: .f32
    std::string operands;
    std::string note;                   // after everything, behind a semicolon
};
std::string text_register(int n);                       // r0 to r12, sp, lr, pc
std::string text_number(uint32_t v);                    // #9, #0x10
std::string text_shift(const Instr& i);                 // ", lsl #2", ", ror r3", ", rrx" or nothing
std::string text_address(const Instr& i);               // [r1, #-4]!  [r1], r2, lsl #2
bool text_v6(const Instr& i, Text& t);                  // format_v6.cpp: the instructions of the ARMv6 and of VFP. t.name is op_name(i.op) before it

}  // namespace nue::legacy::arm::tool::a32
