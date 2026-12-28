// SPIR-V as text: what a failed test prints. Types and constants have names that say what they are (%v4float, %float_0_5), ids with an OpName have that one, the others
// their number. In front of each line is the offset of its first word, the number in Evaluator's messages. Damaged modules are printed as far as they can be read.
//
//      41:             %v4float = OpTypeVector %float 4
//     163:                  %31 = OpFMul %v4float %29 %30
#pragma once
#include <cstdint>
#include <span>
#include <string>

namespace nue::legacy::spirv {

std::string disassemble(std::span<const uint32_t> words);

}  // namespace nue::legacy::spirv
