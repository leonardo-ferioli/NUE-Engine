// What the recompiler says about a word: whether it is an instruction of a processor and has a translation (src/legacy/mips/decode, emit). For the tests that ask whether the interpreter carries out the same ones, and
// for the makers of the guests that have all of them (make_every.hpp). And the words to ask about.
#pragma once

#include "emit/groups.hpp"

#include <string>

extern "C" {
#include "instructions/RabbitizerInstruction.h"
#include "instructions/RabbitizerInstructionR3000GTE.h"
#include "instructions/RabbitizerInstructionR4000Allegrex.h"
#include "instructions/RabbitizerInstructionR5900.h"
}

namespace nue::legacy::mips::test {

class Translator {
public:
    static constexpr uint32_t kAddress = 0x00100000;

    explicit Translator(Profile profile) {
        program_.profile = profile;
        program_.sections.resize(1);
        program_.sections[0].name = ".text";
        program_.sections[0].address = kAddress;
        program_.sections[0].code = true;
        analysis_.functions.resize(1);
        analysis_.functions[0].address = kAddress;
        analysis_.functions[0].size = 4;
    }
    recomp::Instruction decode(uint32_t word) const { return recomp::decode(program_.profile, kAddress, word); }
    bool translates(const recomp::Instruction& i) {
        if (!i.valid) return false;
        recomp::Problems problems;
        text_.clear();
        recomp::Unit unit(program_, config_, analysis_, 0, text_, problems);
        unit.set_next(kAddress + 4);
        if (i.jump()) return true;
        if (i.branch()) return condition_integer(unit, i, &text_) || condition_fpu(unit, i, &text_) || condition_vu0(unit, i, &text_) || condition_vfpu(unit, i, &text_);
        translate(unit, i);
        return problems.list().empty();
    }
    // The word without the bits that are in no field of its instruction. The decoder refuses an instruction that has such bits (decode, valid); the processors do not look at them.
    uint32_t plain(uint32_t word) const {
        const recomp::Instruction i = decode(word);
        if (i.valid) return word;
        if (program_.profile == Profile::r3000a || program_.profile == Profile::iop) {
            if (i.op() == 0x01) return (word & 0xFFE0FFFFu) | ((i.rt() & 0x1E) == 0x10 ? 0x10u | (i.rt() & 1) : i.rt() & 1) << 16;      // bltz, bgez, bltzal, bgezal for every number in rt
            if (i.op() == 0x10 && i.rs() >= 0x10 && i.function() == 0x10) return 0x42000010;                                       // rfe
        }
        if (i.id == RABBITIZER_INSTR_ID_cpu_syscall) return word;        // its code has twenty bits; the decoder gives it ten
        if (program_.profile == Profile::r5900 && i.id == RABBITIZER_INSTR_ID_cpu_multu) return word & ~0x7C0u;                        // it writes rd, which the decoder does not know
        RabbitizerInstruction r;
        switch (program_.profile) {
        case Profile::r3000a: RabbitizerInstructionR3000GTE_init(&r, word, kAddress); RabbitizerInstructionR3000GTE_processUniqueId(&r); break;
        case Profile::r5900: RabbitizerInstructionR5900_init(&r, word, kAddress); RabbitizerInstructionR5900_processUniqueId(&r); break;
        case Profile::allegrex: RabbitizerInstructionR4000Allegrex_init(&r, word, kAddress); RabbitizerInstructionR4000Allegrex_processUniqueId(&r); break;
        default: RabbitizerInstruction_init(&r, word, kAddress); RabbitizerInstruction_processUniqueId(&r); break;
        }
        const uint32_t named = word & RabbitizerInstruction_getValidBits(&r);
        RabbitizerInstructionR3000GTE_destroy(&r);
        return named;
    }

private:
    Program program_;
    recomp::Config config_;
    recomp::Analysis analysis_;
    std::string text_;
};

// Words of all opcodes. Where bits outside of the opcode say which instruction it is (coprocessors, SPECIAL, REGIMM, MMI, the PSP's vector unit): every value of the lower half, and every value of the ten bits between the
// opcode and it, each with a few different numbers in the rest. Elsewhere registers and numbers are all that is left, and a few do. random() gives 32 bits.
// Instructions with few fields hardly come up this way without a bit too many (vone, vmzero, vsqrt, vnop): whoever wants all of them looks at Translator::plain(word) too, when the decoder refuses the word.
template <class Random, class Each> void every_word(Random&& random, Each&& each) {
    constexpr uint32_t with_functions[] = {0x00, 0x01, 0x10, 0x11, 0x12, 0x18, 0x19, 0x1B, 0x1C, 0x1F, 0x34, 0x37, 0x3C, 0x3F};
    for (uint32_t op = 0; op < 64; ++op) {
        bool many = false;
        for (const uint32_t o : with_functions) many = many || o == op;
        if (!many) {
            for (uint32_t k = 0; k < 256; ++k) each(op << 26 | (random() & (k & 1 ? 0x03FFFFFFu : k & 2 ? 0x03E0FFFFu : k & 4 ? 0x001FFFFFu : k & 8 ? 0x03FF0000u : 0x0000FFFFu)));
            continue;
        }
        for (uint32_t low = 0; low < 0x10000; ++low) {
            each(op << 26 | low);
            each(op << 26 | (random() & 0x03FF0000u) | low);
        }
        for (uint32_t high = 0; high < 0x400; ++high) {
            for (uint32_t function = 0; function < 64; ++function) {
                each(op << 26 | high << 16 | function);
                each(op << 26 | high << 16 | (random() & 0xFFC0u) | function);
            }
            for (uint32_t sizes = 0; sizes < 4; ++sizes) for (uint32_t k = 0; k < 2; ++k) each(op << 26 | high << 16 | (random() & 0x7F7Fu) | (sizes & 1 ? 0x80u : 0u) | (sizes & 2 ? 0x8000u : 0u));
        }
    }
}

}  // namespace nue::legacy::mips::test
