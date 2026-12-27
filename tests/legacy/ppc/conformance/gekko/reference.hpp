// pureikyubu's interpreter as a function: registers and memory in, one instruction, registers and memory out.
#pragma once
#include "conformance/gekko/state.hpp"

namespace nue::legacy::ppc::test {

struct Outcome {
    bool known = false;                                                 // the interpreter has the instruction
    bool outside = false;                                               // it reached memory that is not there: only when it is given another instruction's registers
    uint32_t next = 0;                                                  // where the program goes on
};
// Runs `word`, which lies at `address`, in the host's present rounding mode.
Outcome run_reference(uint32_t word, uint32_t address, State& state, uint8_t* memory);

}  // namespace nue::legacy::ppc::test
