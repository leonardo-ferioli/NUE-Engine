// A cartridge with every instruction but HALT and STOP, each four times with other operands, for make_single.cpp and test_single.cpp. A RET is behind each, and everywhere else.
#pragma once

#include "emit_support.hpp"

#include <algorithm>

namespace nue::legacy::sm83::test {

struct Case { uint16_t address; uint16_t opcode; uint16_t operand; };        // in bank 1; opcode as in isa::row
struct SingleCartridge { std::vector<uint8_t> rom; std::vector<Case> cases; };

inline SingleCartridge single_cartridge() {
    SingleCartridge s;
    s.rom.assign(0x8000, 0xC9);
    const uint8_t start[] = {0xC3, 0x50, 0x01};
    std::copy(std::begin(start), std::end(start), s.rom.begin() + 0x0100);
    for (unsigned i = 0; i < 24; ++i) s.rom[0x0150 + i] = 0x00;    // enough of a program for the tool to take it for one
    s.rom[0x0168] = 0x18;                                          // JR to itself
    s.rom[0x0169] = 0xFE;

    Random random{16};
    unsigned at = 0x4000, before = 0x4000;
    for (unsigned op = 0; op < 0x200; ++op) {
        const isa::Row row = isa::row(op);
        if (!(row.flags & isa::kExists) || (row.flags & isa::kStops)) continue;
        for (unsigned n = 0; n < 4; ++n) {
            unsigned operand = 0;
            // Of 16 bits: the instruction before, which jumps reach inside of the function; the last address, where the second byte of LD (n16),SP goes to 0000; the bank register; anything.
            if (row.length == 3) operand = n == 0 ? before : n == 1 ? 0xFFFF : n == 2 ? 0x2F00 + random(256) : random(0x10000);
            // Of 8: nothing; -1, which for a JR is its own second byte (another instruction: RST 38); the most negative one; anything.
            else if (row.length == 2 && op < 0x100) operand = n == 0 ? 0x00 : n == 1 ? 0xFF : n == 2 ? 0x80 : random(256);
            s.cases.push_back({uint16_t(at), uint16_t(op), uint16_t(operand)});
            before = at;
            if (op & 0x100) s.rom[at++] = 0xCB;
            s.rom[at++] = uint8_t(op);
            if (op < 0x100 && row.length > 1) s.rom[at++] = uint8_t(operand);
            if (row.length > 2) s.rom[at++] = uint8_t(operand >> 8);
            ++at;                                                  // the RET
        }
    }
    return s;
}

}  // namespace nue::legacy::sm83::test
