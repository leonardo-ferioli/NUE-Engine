// One MIPS instruction as every part of the tool sees it (analysis, emitter, messages): rabbitizer's decoding, the fields of the word, and the answers to the questions that delay slots
// raise. One decoder for all of them, so they never disagree about what a word is.
#pragma once

#include "nue_legacy/mips/profile.hpp"

#include <cstdint>
#include <string>

extern "C" {
#include "instructions/RabbitizerInstrDescriptor.h"
#include "instructions/RabbitizerInstrId.h"
}

namespace nue::legacy::mips::recomp {

struct Instruction {
    uint32_t address = 0, word = 0;
    RabbitizerInstrId id = RABBITIZER_INSTR_ID_cpu_INVALID;     // compare with RABBITIZER_INSTR_ID_cpu_addiu, _r3000gte_RTPS, _r5900_paddw, _r4000allegrex_ext, ...
    const RabbitizerInstrDescriptor* descriptor = nullptr;
    Profile profile = Profile::none;
    bool valid = false;                                          // an instruction this processor has, with its fixed bits right

    unsigned op() const { return word >> 26; }
    unsigned rs() const { return word >> 21 & 31; }
    unsigned rt() const { return word >> 16 & 31; }
    unsigned rd() const { return word >> 11 & 31; }
    unsigned sa() const { return word >> 6 & 31; }
    unsigned function() const { return word & 63; }
    unsigned ft() const { return rt(); }
    unsigned fs() const { return rd(); }
    unsigned fd() const { return sa(); }
    uint32_t imm() const { return word & 0xFFFF; }
    int32_t simm() const { return int16_t(word & 0xFFFF); }
    uint32_t code() const { return word >> 6 & 0xFFFFF; }        // syscall, break

    bool nop() const { return word == 0; }
    bool branch() const { return descriptor->isBranch; }         // conditional or `b`: the target is in the instruction, relative
    bool likely() const { return descriptor->isBranchLikely; }   // the delay slot runs only when the branch is taken
    bool jump() const { return descriptor->isJump; }             // j, jal, jr, jalr
    bool jump_register() const { return descriptor->isJump && !descriptor->isJumpWithAddress; }
    bool links() const { return descriptor->doesLink; }
    bool returns() const { return jump_register() && !links() && rs() == 31; }     // jr ra
    bool transfers() const { return branch() || jump(); }        // has a delay slot
    bool always() const;                                         // `b`, or any jump: control never goes on after the delay slot (a call comes back there)
    uint32_t target() const;                                     // of branch(), and of j and jal

    // General registers as bits (bit n = $n). $0 is never in them.
    uint32_t reads() const;
    uint32_t writes() const;
    bool loads_late() const;                                     // R3000A: the next instruction still sees the old value of the register this one writes

    std::string text() const;                                    // "addiu       $sp, $sp, -0x18"
};

Instruction decode(Profile profile, uint32_t address, uint32_t word);

}  // namespace nue::legacy::mips::recomp
