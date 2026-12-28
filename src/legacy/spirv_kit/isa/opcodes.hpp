// SPIR-V's instructions as data: what the reader checks an instruction's words with and what the disassembler prints. The tables are opcodes.inc and names.inc.
//
// The operands of an instruction are letters: T result type, R result, i id, n number, s text, c a constant's value, x function of GLSL.std.450, q instruction inside
// OpSpecConstantOp, and names with a table: C capability, E execution model, X execution mode, S storage class, D decoration, d dimension, f image format, m addressing
// model, o memory model, g source language, A memory access, M image operands, F function control, L loop control, l selection control. w is a pair of a number and an
// id, W one of an id and a number, p one of two ids. ? may be absent, * any number of them.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::spirv::isa {

struct OpInfo {
    uint32_t number;
    const char* name;
    const char* shape;
    uint32_t capability;                          // that a shader must declare for it; 0: none
};
const OpInfo* find(uint32_t op);                  // nullptr: no instruction of a shader
std::string op_name(uint32_t op);                 // "OpFAdd"; "opcode 9999"
const char* name_of(char kind, uint32_t value);   // nullptr: has no name here. 'b' are the built-in variables

struct Piece { char kind; uint32_t at, count; };  // one operand: its first word, counted from the instruction's, and how many
// Cuts an instruction into operands. What it returns says why that cannot be done; it is empty when it can. What was cut before the trouble is in `out`.
std::string cut(std::span<const uint32_t> instruction, std::vector<Piece>& out);

std::string read_text(std::span<const uint32_t> words);

}  // namespace nue::legacy::spirv::isa
