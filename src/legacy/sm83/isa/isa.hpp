// The 500 instructions of the SM83, for the tool and the tests: what the bytes at an address are, how long they take, where they go. Computed from the fields of the opcode, not typed in as a table, so the
// interpreter (which decodes by the same fields) and this have one rule between them; nue_test_legacy_sm83_isa compares lengths and cycles with tables written another way.
#pragma once

#include <cstdint>
#include <string>

namespace nue::legacy::sm83::isa {

enum Flags : uint16_t {
    kExists = 1 << 0,              // clear: one of the eleven missing opcodes. Meeting one means the bytes are data
    kJump = 1 << 1,                // JP, JR
    kCall = 1 << 2,                // CALL, RST: pushes the address of the next instruction
    kReturn = 1 << 3,              // RET, RETI
    kConditional = 1 << 4,         // the four above: may also go on
    kIndirect = 1 << 5,            // JP HL
    kRelative = 1 << 6,            // JR
    kStops = 1 << 7,               // HALT, STOP
    kReads = 1 << 8, kWrites = 1 << 9,        // memory at an address in a register or in the instruction; the stack is not counted
    kHigh = 1 << 10,               // LDH: the address is FF00 + n8 or FF00 + C
};

// Opcodes 0000 to 00FF, and 0100 to 01FF for the second byte after CB.
struct Row {
    uint16_t flags = 0;
    uint8_t length = 0;                         // bytes, the CB included
    uint8_t cycles = 0, cycles_taken = 0;       // machine cycles; `taken` is the same for what has no condition
};
Row row(unsigned opcode);
// The canonical text with n8, n16 and e8 where operands go: "LD (HL+),A", "JR NZ,e8", "ADD A,n8", "RST 28". Empty for missing opcodes and for CB alone.
std::string text(unsigned opcode);

struct Instruction {
    uint16_t address = 0;
    uint16_t opcode = 0;                        // as in row(): 0x100 set for the CB page
    uint8_t length = 0;
    uint16_t operand = 0;                       // n8, e8 (as a byte) or n16
    uint16_t flags = 0;
    uint16_t next() const { return uint16_t(address + length); }
    // Of JP, JR, CALL with an address in the instruction, and RST.
    uint16_t target() const;
    std::string text() const;                   // with the operand: "LD A,1D", "JR NZ,0159"
};
// `bytes`: the three bytes at `address` (as many as the instruction needs are looked at).
Instruction decode(uint16_t address, const uint8_t bytes[3]);

}  // namespace nue::legacy::sm83::isa
