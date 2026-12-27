// The few instructions that end in a fault which recompiled code finds itself, read from the title's memory. A handler that repaired the registers wants the instruction once
// more, one that gives up on it adds its length to eip; the translated code can only go on behind it. So the first is done here, and the second needs the length.
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::seh {

struct Instruction {
    uint32_t bytes = 0;                 // 0: another one, or no memory there
    uint8_t opcode = 0;                 // the first byte that is no prefix
    uint8_t digit = 0;                  // bits 3 to 5 of the byte that says what the operand is
    uint8_t immediate = 0;              // of int and aam
    uint8_t reg = 0;                    // the operand, when it is a register
    bool words = false;                 // a prefix makes the operands 16 bits wide
    bool in_memory = false;
    uint32_t address = 0;               // the operand, when it is memory, with the registers as they are in ctx
};
// div, idiv, aam, bound, into, int, int1, int3, fwait, and FF for calls.
Instruction read_instruction(X86Context& ctx, uint32_t address);
// What the fault of this instruction is called when the processor's layer reports `status`; 0 when the instruction has no such fault.
uint32_t fault_of(const Instruction& i, uint32_t status);
// Executes it with the registers of ctx. 0, or the fault that it ends with.
uint32_t repeat(X86Context& ctx, const Instruction& i);

}  // namespace nue::legacy::xbox::system::seh
