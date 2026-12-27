// Programs made by chance that live in memory and are rewritten all the time, by themselves and by code in the ROM: for make_ram_random.cpp, test_ram_random.cpp and test_trace_promise.cpp. One cartridge for all of them;
// what makes them different is what memory and the registers hold at the start.
//
// Everything outside of the program is RST 00, which goes to a routine that counts and takes one of 256 snippets: it changes some bytes of the program and goes back into it.
#pragma once

#include "trace_support.hpp"

#include <algorithm>
#include <initializer_list>

namespace nue::legacy::sm83::test {

class RewrittenPrograms {
public:
    static constexpr unsigned kPrograms = 40;
    static constexpr uint64_t kUntil = 2500 * 8;
    static constexpr uint16_t kAt = 0xC000;
    static constexpr unsigned kMost = 96;                          // bytes of a program

    RewrittenPrograms() : rom_(0x10000, 0xC7) {
        for (unsigned v = 0; v < 0x40; v += 8) put(v, {0xC3, 0x80, 0x00});
        std::fill(rom_.begin() + 0x40, rom_.begin() + 0x80, uint8_t(0));             // interrupts slide into the routine
        // LD HL,DFF0; INC (HL); LD A,(HL); AND A,0F; ADD A,02; LD B,A; LD A,(HL); SWAP A; AND A,F0; LD L,A; LD H,B; LD SP,D800; JP HL
        put(0x0080, {0x21, 0xF0, 0xDF, 0x34, 0x7E, 0xE6, 0x0F, 0xC6, 0x02, 0x47, 0x7E, 0xCB, 0x37, 0xE6, 0xF0, 0x6F, 0x60, 0x31, 0x00, 0xD8, 0xE9});
        put(0x0100, {0xC3, 0x80, 0x00});
        Random random{44};
        for (unsigned n = 0; n < 256; ++n) {
            size_t at = 0x0200 + n * 16;
            for (unsigned writes = random(3); writes; --writes) {  // LD HL,n16; LD (HL),n8
                put(at, {0x21, uint8_t(random(kMost)), 0xC0, 0x36, random(4) ? useful(random) : uint8_t(random(256))});
                at += 5;
            }
            put(at, {0xC3, random(4) ? uint8_t(0) : uint8_t(random(kMost)), 0xC0});
        }
    }
    const std::vector<uint8_t>& rom() const { return rom_; }

    // Memory and registers of one program.
    void start(Console& m, unsigned program) const {
        Random random{program * 7919 + 1};
        for (unsigned a = 0x8000; a < 0xFF00; ++a) m.put(uint16_t(a), 0xC7);
        m.put(0xDFF0, 0);
        const unsigned size = program % 3 == 0 ? 24 : program % 3 == 1 ? 48 : kMost;
        std::vector<uint8_t> code(size);
        for (uint8_t& b : code) b = program % 4 == 0 ? anything(random) : useful(random);
        for (unsigned k = 0; k + 2 < size; ++k) {                  // addresses that lie in the program itself
            if (code[k] != 0xEA && code[k] != 0xCD && code[k] != 0xC3 && code[k] != 0x21) continue;
            code[k + 1] = uint8_t(random(size));
            code[k + 2] = random(8) ? 0xC0 : 0xE0;                 // through the echo
        }
        for (unsigned k = 0; k < size; ++k) m.put(uint16_t(kAt + k), code[k]);
        Context& c = m.c;
        c.a = uint8_t(random(256));
        c.f = uint8_t(random(16) << 4);
        set_bc(c, random(0x10000));
        set_de(c, random(0x10000));
        set_hl(c, 0xC000 + random(size));
        c.sp = 0xD000;
        c.pc = kAt;
    }

private:
    void put(size_t at, std::initializer_list<uint8_t> bytes) { for (uint8_t b : bytes) rom_[at++] = b; }
    static uint8_t anything(Random& random) {
        for (;;) {
            const uint8_t op = uint8_t(random(256));
            if (op == 0xCB || ((isa::row(op).flags & isa::kExists) && !(isa::row(op).flags & isa::kStops))) return op;
        }
    }
    static uint8_t useful(Random& random) {
        static const uint8_t kOpcodes[] = {0x04, 0x05, 0x0C, 0x3C, 0x3E, 0x06, 0x78, 0x80, 0x34, 0x36, 0x2C, 0x20, 0x28, 0x18, 0xC5, 0xC1, 0xCB, 0xC8, 0xC0, 0x22, 0xEA, 0xCD, 0xC9, 0x23};
        return kOpcodes[random(sizeof kOpcodes)];
    }
    std::vector<uint8_t> rom_;
};

}  // namespace nue::legacy::sm83::test
