// One instruction at an address of the program, decoded by Zydis, and where it leads. Instructions are decoded again whenever they are needed: a game has a million
// of them, and a decoded one takes a kilobyte.
#pragma once
#include <Zydis/Zydis.h>

#include "nue_legacy/x86/program.hpp"

#include <string>

namespace nue::legacy::x86::tool {

struct Insn {
    uint32_t address = 0;
    ZydisDecodedInstruction d{};
    ZydisDecodedOperand op[ZYDIS_MAX_OPERAND_COUNT]{};
    bool valid = false;                                             // false: no instruction here, no code section, or bytes that the file does not have

    uint32_t end() const { return address + d.length; }
    ZydisMnemonic mnemonic() const { return d.mnemonic; }
    unsigned operands() const { return d.operand_count_visible; }
    bool has(ZydisInstructionAttributes attribute) const { return (d.attributes & attribute) != 0; }
    uint32_t relative() const { return end() + uint32_t(op[0].imm.value.s); }      // of a relative call or jump
};

// What comes after an instruction.
struct Flow {
    enum Kind : uint8_t { Next, Jump, Branch, Call, IndirectJump, IndirectCall, Return, Stop } kind = Next;    // Branch: `target` or the next one
    uint32_t target = 0;                                            // Jump, Branch, Call
    uint32_t next = 0;                                              // where it goes on; for Call and IndirectCall if the callee returns
};

class Decoder {
public:
    explicit Decoder(const Program& program);
    Insn at(uint32_t address) const;
    Flow flow(const Insn& i) const;                                 // by the instruction alone: neither jump tables nor callees that do not return
    std::string text(const Insn& i) const;                          // Intel syntax

private:
    const Program& program_;
    ZydisDecoder decoder_;
    ZydisFormatter formatter_;
};

inline bool is_register(const ZydisDecodedOperand& o) { return o.type == ZYDIS_OPERAND_TYPE_REGISTER; }
inline bool is_memory(const ZydisDecodedOperand& o) { return o.type == ZYDIS_OPERAND_TYPE_MEMORY; }
inline bool is_immediate(const ZydisDecodedOperand& o) { return o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE; }
inline bool is_absolute(const ZydisDecodedOperand& o) {             // [disp32]
    return is_memory(o) && o.mem.base == ZYDIS_REGISTER_NONE && o.mem.index == ZYDIS_REGISTER_NONE && o.mem.segment != ZYDIS_REGISTER_FS && o.mem.segment != ZYDIS_REGISTER_GS;
}

}  // namespace nue::legacy::x86::tool
