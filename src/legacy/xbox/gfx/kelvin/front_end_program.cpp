// kProgramRun: a vertex program that runs once, without a vertex. Its input is register v0 (kProgramRunData) and what it leaves are constants, which the programs of the
// following draws read. The game's Direct3D has it as "vertex state shader".
#include "kelvin/front_end.hpp"

#include "nv2a_vsh_emulator.h"

namespace nue::legacy::xbox::gfx {
namespace {

// The interpreter trusts its program. Words that a game left half written must not take it outside its registers.
bool safe(const Nv2aVshOperation& op, unsigned inputs, float address) {
    if (op.opcode == NV2AOP_NOP) return true;
    for (unsigned n = 0; n < inputs; ++n) {
        const Nv2aVshInput& in = op.inputs[n];
        if (in.type == NV2ART_NONE) { if (n) break; return false; }
        if (in.type == NV2ART_CONTEXT) {
            if (in.is_relative && !(address > -256 && address < 256)) return false;
            const int row = int(in.index) + (in.is_relative ? int(address) : 0);
            if (row < 0 || row > 191) return false;
        } else if (in.type == NV2ART_TEMPORARY ? in.index > 12 : in.type != NV2ART_INPUT || in.index > 15) {
            return false;
        }
    }
    for (const Nv2aVshOutput& out : op.outputs) {
        if (out.type == NV2ART_INPUT) return false;
        if (out.type == NV2ART_OUTPUT && out.index > 12) return false;
        if (out.type == NV2ART_TEMPORARY && out.index > 11) return false;
        if (out.type == NV2ART_CONTEXT && out.index > 191) return false;
    }
    return true;
}

}  // namespace

void FrontEnd::run_program(uint32_t start) {
    Nv2aVshCPUFullExecutionState registers;
    Nv2aVshExecutionState run = nv2a_vsh_emu_initialize_full_execution_state(&registers);
    std::memcpy(registers.input_regs, &state_.registers[kProgramRunData / 4], 16);
    std::memcpy(registers.context_regs, state_.constants.data(), sizeof registers.context_regs);
    bool written[192] = {};
    for (uint32_t slot = start;; ++slot) {
        Nv2aVshStep step;
        if (slot >= state_.program.size()) return links_.say_once("a program to run once has no end");
        if (nv2a_vsh_parse_step(&step, state_.program[slot].data()) != NV2AVPR_SUCCESS || !safe(step.mac, 3, registers.address_reg[0]) || !safe(step.ilu, 1, registers.address_reg[0]))
            return links_.say_once("a program to run once has an instruction that is not one");
        if (step.mac.opcode == NV2AOP_ARL) step.mac.outputs[0].writemask = NV2AWM_X;       // the interpreter leaves this at 0, and the address register would never change
        nv2a_vsh_emu_apply(&run, &step);
        for (const Nv2aVshOperation* op : {&step.mac, &step.ilu})
            if (op->opcode != NV2AOP_NOP)
                for (const Nv2aVshOutput& out : op->outputs) if (out.type == NV2ART_CONTEXT) written[out.index] = true;
        if (step.is_final) break;
    }
    // Through set_constant: a row that the fixed function shares changes there as well.
    for (uint32_t row = 0; row < 192; ++row) {
        if (!written[row]) continue;
        for (uint32_t c = 0; c < 4; ++c) {
            uint32_t bits;
            std::memcpy(&bits, &registers.context_regs[4 * row + c], 4);
            set_constant(row, c, bits);
        }
    }
}

}  // namespace nue::legacy::xbox::gfx
