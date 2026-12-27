// Every instruction but HALT and STOP in memory, a RET behind each, for make_ram.cpp and test_ram_each.cpp: at C000, where the program changes all operands, and at D000, where it changes none.
#pragma once

#include "emit_support.hpp"

namespace nue::legacy::sm83::test {

inline constexpr uint16_t kChanging = 0xC000, kFixed = 0xD000;

struct InMemory { uint16_t offset; uint16_t opcode; uint8_t length; };
struct EachInMemory { std::vector<uint8_t> bytes; std::vector<InMemory> cases; std::vector<uint16_t> operands; };       // operands: offsets of their bytes

inline EachInMemory each_in_memory() {
    EachInMemory m;
    Random random{76};
    for (unsigned op = 0; op < 0x200; ++op) {
        const isa::Row row = isa::row(op);
        if (!(row.flags & isa::kExists) || (row.flags & isa::kStops)) continue;
        m.cases.push_back({uint16_t(m.bytes.size()), uint16_t(op), row.length});
        if (op & 0x100) m.bytes.push_back(0xCB);
        m.bytes.push_back(uint8_t(op));
        if (op < 0x100) for (unsigned k = 1; k < row.length; ++k) {
            m.operands.push_back(uint16_t(m.bytes.size()));
            // In the block that does not change: a jump goes to itself, and other addresses are often the instruction's own, so that a write hits it.
            const bool jumps = (row.flags & (isa::kJump | isa::kCall)) != 0;
            const uint8_t own = k == 1 ? uint8_t(m.cases.back().offset) : uint8_t(kFixed >> 8 | m.cases.back().offset >> 8);
            m.bytes.push_back(row.length == 3 && (jumps || random(2)) ? own : jumps ? uint8_t(0xFE) : uint8_t(random(256)));
        }
        m.bytes.push_back(0xC9);
    }
    return m;
}

}  // namespace nue::legacy::sm83::test
