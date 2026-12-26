// The PowerPC instructions as data, and the decoder over them. ops.inc is written by gen_isa.py; nothing of a disassembler under the GPL is used.
//
//   const Insn i = decode(word, address, profile(Cpu::Gekko));
//   if (i.op == Op::lwz) use(i.rd(), i.ra(), i.simm());
#pragma once
#include "nue_legacy/ppc/program.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::ppc::tool {

enum class Ext : uint8_t { Base, Ppc64, Paired, Altivec, Vmx128 };

// ---- what one processor of the family has
struct Profile {
    Cpu cpu = Cpu::Cell;
    const char* name = "";              // in configurations: cell, gekko, broadway, espresso
    const char* macro = "";             // PPC_PROFILE_<this> in the generated ppc_config.h
    bool mode64 = false;                // record forms, carries, overflow and the test of CTR use 64 bits
    bool doublewords = false;           // ld, std, rldicl, mulld, fcfid ... exist
    bool altivec = false, paired = false;   // what primary opcode 4 means
    bool supervisor = false;            // mfmsr, rfi, mtsr and the system's SPRs are expected in the image
    bool user_gqr = false;              // the GQRs are SPR 896-903 (as well)
    uint32_t dcbz_bytes = 32;
    uint32_t first_saved_vr = 32;       // v20 on the Cell, none elsewhere
    bool has(Ext e) const { return e == Ext::Base || (e == Ext::Ppc64 && doublewords) || (e == Ext::Altivec && altivec) || (e == Ext::Paired && paired); }
};
const Profile& profile(Cpu cpu);
const Profile* find_profile(const std::string& name);       // null: unknown

// ---- instructions
enum class Op : uint16_t {
    invalid,
#define PPC_FIELD(...)
#define PPC_OP(id, ...) id,
#include "ops.inc"
#undef PPC_OP
#undef PPC_FIELD
    count
};
enum class Field : uint8_t {
    none,
#define PPC_FIELD(id, ...) id,
#define PPC_OP(...)
#include "ops.inc"
#undef PPC_OP
#undef PPC_FIELD
};
enum class Kind : uint8_t { Number, Gpr, Fpr, Vr, CrField, CrBit, Branch, Offset, Spr };
struct FieldInfo { const char* name; Kind kind; bool sign; uint8_t shift; struct { uint8_t first, last; } part[3]; };
enum Modifier : uint8_t { kOe = 1, kRc = 2, kLk = 4, kAa = 8, kRcAv = 16, kRc128 = 32, kT = 64 };
struct OpInfo { const char* name; uint32_t mask, pattern; Ext ext; uint8_t modifiers; Field operands[6]; };
const OpInfo& info(Op op);
const FieldInfo& info(Field field);

struct Insn {
    uint32_t word = 0, address = 0;
    Op op = Op::invalid;

    uint32_t bits(uint32_t first, uint32_t last) const { return word << first >> (32 - (last - first)); }      // [first, last), 0 = the most significant bit
    uint32_t rd() const { return bits(6, 11); }         // also rS, frD, frS, vD, vS, BO, TO
    uint32_t ra() const { return bits(11, 16); }        // also frA, vA, BI, the immediate of the vector forms
    uint32_t rb() const { return bits(16, 21); }        // also frB, vB, SH, NB
    uint32_t rc() const { return bits(21, 26); }        // also frC, vC, MB
    uint32_t me() const { return bits(26, 31); }
    int32_t simm() const { return int16_t(word & 0xFFFF); }
    uint32_t uimm() const { return word & 0xFFFF; }
    int32_t ds() const { return int16_t(word & 0xFFFC); }
    int32_t ps_offset() const { return int32_t(word << 20) >> 20; }
    uint32_t crfd() const { return bits(6, 9); }
    uint32_t crfs() const { return bits(11, 14); }
    uint32_t spr() const { return bits(16, 21) << 5 | bits(11, 16); }          // also the time base's number
    bool l() const { return bits(10, 11) != 0; }
    bool record() const { return word & 1; }            // Rc
    bool link() const { return word & 1; }              // LK
    bool absolute() const { return word & 2; }          // AA
    bool overflow() const { return word >> 10 & 1; }    // OE
    bool record_vector() const { return word >> 10 & 1; }
    // The target of b and bc.
    uint32_t target() const {
        const int32_t distance = op == Op::b ? int32_t(word << 6) >> 6 & ~3 : int32_t(int16_t(word & 0xFFFC));
        return absolute() ? uint32_t(distance) : address + uint32_t(distance);
    }
    int32_t operand(Field f) const;                     // as the table describes it: signed, shifted
};

Insn decode(uint32_t word, uint32_t address, const Profile& cpu);      // op == invalid: no instruction of this processor
std::string text(const Insn& i);                                       // "lwz r3, 8(r4)": for the comments of the generated code and for messages

// The word of an instruction from its operands, in the order of the table; the modifiers are bits of Modifier. For tests and the assembler.
uint32_t encode(Op op, std::initializer_list<int32_t> operands, uint32_t modifiers = 0);

}  // namespace nue::legacy::ppc::tool
