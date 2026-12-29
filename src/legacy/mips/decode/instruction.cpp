#include "decode/instruction.hpp"

#include <vector>

extern "C" {
#include "common/RabbitizerConfig.h"
#include "instructions/RabbitizerInstruction.h"
#include "instructions/RabbitizerInstructionR3000GTE.h"
#include "instructions/RabbitizerInstructionR4000Allegrex.h"
#include "instructions/RabbitizerInstructionR5900.h"
#include "instructions/RabbitizerInstructionRsp.h"
}

namespace nue::legacy::mips::recomp {

static void configure() {
    // rabbitizer's settings are global. No pseudo-instructions: the text beside the generated code names what the word is.
    RabbitizerConfig_Cfg.regNames.gprAbiNames = RABBITIZER_ABI_O32;
    RabbitizerConfig_Cfg.pseudos.enablePseudos = false;
}

static void initialise(RabbitizerInstruction* r, Profile profile, uint32_t address, uint32_t word) {
    switch (profile) {
    case Profile::r3000a:
        RabbitizerInstructionR3000GTE_init(r, word, address);
        RabbitizerInstructionR3000GTE_processUniqueId(r);
        break;
    case Profile::r5900:
        RabbitizerInstructionR5900_init(r, word, address);
        RabbitizerInstructionR5900_processUniqueId(r);
        break;
    case Profile::allegrex:
        RabbitizerInstructionR4000Allegrex_init(r, word, address);
        RabbitizerInstructionR4000Allegrex_processUniqueId(r);
        break;
    case Profile::rsp:
        RabbitizerInstructionRsp_init(r, word, address);
        RabbitizerInstructionRsp_processUniqueId(r);
        break;
    default:
        RabbitizerInstruction_init(r, word, address);
        RabbitizerInstruction_processUniqueId(r);
        break;
    }
}

// rabbitizer decodes the R3000A with the table of the VR4300, which has more: whatever came after MIPS I is data taken for code.
static bool mips1(const Instruction& i) {
    switch (i.op()) {
    case 0x00: switch (i.function()) {
        case 0x00: case 0x02: case 0x03: case 0x04: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0C: case 0x0D: case 0x10: case 0x11: case 0x12: case 0x13: case 0x18: case 0x19:
        case 0x1A: case 0x1B: case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x2A: case 0x2B: return true;
        default: return false;
    }
    case 0x01: return i.rt() == 0 || i.rt() == 1 || i.rt() == 0x10 || i.rt() == 0x11;
    case 0x10: return i.rs() == 0 || i.rs() == 4 || i.word == 0x42000010;                    // mfc0, mtc0, rfe
    case 0x11: case 0x13: return false;                                                       // no coprocessor 1 or 3
    case 0x12: return i.profile == Profile::r3000a && (i.rs() == 0 || i.rs() == 2 || i.rs() == 4 || i.rs() == 6 || i.rs() >= 16);
    case 0x32: case 0x3A: return i.profile == Profile::r3000a;
    default: return (i.op() >= 0x02 && i.op() <= 0x0F) || (i.op() >= 0x20 && i.op() <= 0x26) || (i.op() >= 0x28 && i.op() <= 0x2B) || i.op() == 0x2E;
    }
}

// Two things of the R5900 that rabbitizer's tables have wrong: multu also puts the low word in rd, as mult does (there it has two operands, and a word with rd is refused), and
// mflo1 writes rd (there it reads it).
static bool multu_to_rd(const Instruction& i) {
    return i.profile == Profile::r5900 && i.id == RABBITIZER_INSTR_ID_cpu_multu && (i.word & 0xFC0007FFu) == 0x19;
}
static bool mflo1(const Instruction& i) { return i.id == RABBITIZER_INSTR_ID_r5900_mflo1; }

// And two of the PSP: sv.s and sv.q, stores, are said to write their base register instead of reading it, and of ins nobody says that it keeps the bits of rt around the field.
static bool vector_store(const Instruction& i) { return i.id == RABBITIZER_INSTR_ID_r4000allegrex_sv_s || i.id == RABBITIZER_INSTR_ID_r4000allegrex_sv_q; }
static bool ins(const Instruction& i) { return i.id == RABBITIZER_INSTR_ID_r4000allegrex_ins; }

// And one of every processor that has them: sc and scd leave in rt whether they stored. There rt is only read, and an address that was in it would go on being believed.
static bool store_conditional(const Instruction& i) { return i.id == RABBITIZER_INSTR_ID_cpu_sc || i.id == RABBITIZER_INSTR_ID_cpu_scd; }

Instruction decode(Profile profile, uint32_t address, uint32_t word) {
    static const bool configured = (configure(), true);
    (void)configured;
    RabbitizerInstruction r;
    initialise(&r, profile, address, word);
    Instruction i;
    i.address = address;
    i.word = word;
    i.id = r.uniqueId;
    i.descriptor = r.descriptor;
    i.profile = profile;
    i.valid = RabbitizerInstruction_isValid(&r) || multu_to_rd(i);
    if (profile == Profile::r3000a || profile == Profile::iop) {
        const bool known = mips1(i);
        // rfe, and the forms of coprocessor 2 that the decoder of the main table does not name, are instructions all the same
        i.valid = known && (i.valid || word == 0x42000010 || i.op() == 0x12);
    }
    RabbitizerInstructionR3000GTE_destroy(&r);
    return i;
}

bool Instruction::always() const {
    if (jump()) return true;
    if (!branch()) return false;
    return (op() == 0x04 || op() == 0x14) && rs() == 0 && rt() == 0;                          // beq zero, zero
}

uint32_t Instruction::target() const {
    if (branch()) return address + 4 + (uint32_t(simm()) << 2);
    return ((address + 4) & 0xF0000000u) | (word & 0x03FFFFFFu) << 2;
}

uint32_t Instruction::reads() const {
    uint32_t mask = 0;
    if (descriptor->readsRs || vector_store(*this)) mask |= 1u << rs();
    if (descriptor->readsRt || ins(*this)) mask |= 1u << rt();
    if (descriptor->readsRd && !mflo1(*this)) mask |= 1u << rd();
    if (op() == 0x22 || op() == 0x26 || op() == 0x1A || op() == 0x1B) if (descriptor->doesLoad) mask |= 1u << rt();     // lwl, lwr, ldl, ldr keep part of what was there
    return mask & ~1u;
}

uint32_t Instruction::writes() const {
    uint32_t mask = 0;
    if (descriptor->modifiesRs && !vector_store(*this)) mask |= 1u << rs();
    if (descriptor->modifiesRt || store_conditional(*this)) mask |= 1u << rt();
    if (descriptor->modifiesRd || mflo1(*this) || multu_to_rd(*this)) mask |= 1u << rd();
    if (links() && !jump_register()) mask |= 1u << 31;
    return mask & ~1u;
}

bool Instruction::loads_late() const {
    if (!has_load_delay(profile) || !writes()) return false;
    if (descriptor->doesLoad) return op() != 0x32;                                            // lwc2 loads a register of the geometry engine
    return (op() == 0x10 && rs() == 0) || (op() == 0x12 && (rs() == 0 || rs() == 2));         // mfc0, mfc2, cfc2
}

std::string Instruction::text() const {
    RabbitizerInstruction r;
    initialise(&r, profile, address, word);
    std::vector<char> buffer(RabbitizerInstruction_getSizeForBuffer(&r, 0, 0) + 1);
    const size_t n = RabbitizerInstruction_disassemble(&r, buffer.data(), nullptr, 0, 0);
    RabbitizerInstructionR3000GTE_destroy(&r);
    return std::string(buffer.data(), n);
}

}  // namespace nue::legacy::mips::recomp
