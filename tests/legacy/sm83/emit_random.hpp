// A cartridge with some 7,000 instructions made by chance, always the same ones, for make_random.cpp and test_random.cpp. Blocks of straight code follow each other through three banks, with bytes that are nothing
// between them; some instructions are jumped over by a condition. Registers that are used as an address are first bent into work memory (or into high memory, IE and IF for LDH), and the stack stays there, so whatever
// comes out of an instruction, the next ones are still where they were.
#pragma once

#include "emit_support.hpp"

#include <initializer_list>

namespace nue::legacy::sm83::test {

class RandomCartridge {
public:
    static constexpr unsigned kCodeBanks = 3;
    static constexpr uint16_t kEnd = 0x0150 + 20 + 8 * kCodeBanks;                    // a JR to itself
    RandomCartridge() : rom_(0x10000, 0xC9) {
        // Interrupts change a register each, so that it matters between which two instructions they come.
        put(0x0040, {0x04, 0xD9});                                 // INC B; RETI
        put(0x0048, {0xA9, 0xD9});                                 // XOR A,C
        put(0x0050, {0xCB, 0x3A, 0xD9});                           // SRL D
        put(0x0058, {0x37, 0xD9});                                 // SCF
        put(0x0060, {0x2C, 0xD9});                                 // INC L
        put(0x0100, {0xC3, 0x50, 0x01});
        for (size_t i = 0; i < 20; ++i) rom_[0x0150 + i] = 0x00;
        for (unsigned bank = 1; bank <= kCodeBanks; ++bank) {      // LD A,bank; LD (2000),A; JP 4000, and that bank comes back behind it
            const unsigned here = 0x0150 + 20 + 8 * (bank - 1);
            put(here, {0x3E, uint8_t(bank), 0xEA, 0x00, 0x20, 0xC3, 0x00, 0x40});
            fill(bank, here + 8);
        }
        put(kEnd, {0x18, 0xFE});
    }
    const std::vector<uint8_t>& rom() const { return rom_; }
    unsigned instructions() const { return count_; }

private:
    void put(size_t at, std::initializer_list<uint8_t> bytes) { for (uint8_t b : bytes) rom_[at++] = b; }
    void byte(unsigned v) { rom_[at_++] = uint8_t(v); }
    void word(unsigned v) { byte(v); byte(v >> 8); }
    uint16_t here() const { return uint16_t(0x4000 | (at_ & 0x3FFF)); }

    void set(unsigned bit, unsigned reg) { byte(0xCB); byte(0xC0 | bit << 3 | reg); ++count_; }
    void work_memory(unsigned high) { set(7, high); set(6, high); byte(0xCB); byte(0x80 | 5 << 3 | high); ++count_; }          // the high half of a pair: C0 to DF. No flags change
    void stack() { byte(0x31); word(0xC800 + random_(0x1000)); ++count_; }           // LD SP,n16

    void fill(unsigned bank, unsigned back) {
        at_ = size_t(bank) * 0x4000;
        const unsigned until = count_ + 2300;
        while (count_ < until) {
            stack();
            for (unsigned n = 20 + random_(60); n; --n) {
                if (random_(12)) { one(); continue; }
                const bool relative = random_(2) != 0;             // over the next few, or not
                const unsigned condition = random_(4);
                byte((relative ? 0x20 : 0xC2) | condition << 3);
                const size_t hole = at_;
                byte(0);
                if (!relative) byte(0);
                ++count_;
                for (unsigned over = 1 + random_(6); over; --over) one();
                if (relative) rom_[hole] = uint8_t(at_ - hole - 1);
                else { rom_[hole] = uint8_t(here()); rom_[hole + 1] = uint8_t(here() >> 8); }
            }
            const unsigned gap = bank == kCodeBanks ? 0 : random_(60);               // the last bank is one run that is longer than a function
            byte(0xC3);
            word(count_ + 1 < until ? here() + 2u + gap : back);
            ++count_;
            for (unsigned i = 0; i < gap; ++i) byte(random_(256));
        }
    }

    // One instruction that is neither a jump nor sleep, and before it what keeps its address where memory is.
    void one() {
        unsigned op;
        isa::Row row;
        do {
            op = random_(3) ? random_(0x100) : 0x100 + random_(0x100);
            row = isa::row(op);
        } while (!(row.flags & isa::kExists) || (row.flags & (isa::kJump | isa::kCall | isa::kReturn | isa::kStops)));
        const unsigned x = op >> 6 & 3, y = op >> 3 & 7, z = op & 7;
        const bool page = (op & 0x100) != 0;
        if (page ? z == 6 : x == 1 ? y == 6 || z == 6 : x == 2 ? z == 6 : x == 0 && z >= 4 && z <= 6 && y == 6) work_memory(4);
        if (!page && x == 0 && z == 2) work_memory(y < 2 ? 0 : y < 4 ? 2 : 4);
        if (!page && (op == 0xE2 || op == 0xF2)) set(7, 1);        // LDH (C): FF80 to FFFF
        if (!page && op == 0xF9) work_memory(4);                   // LD SP,HL
        if (!page && op == 0xE8) stack();                          // ADD SP,e8
        if (!page && op == 0x31) { stack(); return; }
        if (page) byte(0xCB);
        byte(op);
        ++count_;
        if (page || row.length == 1) return;
        if (row.length == 3) word(row.flags & (isa::kReads | isa::kWrites) ? 0xC000 + random_(0x1FFF) : random_(0x10000));
        else if (row.flags & isa::kHigh) byte(random_(16) ? 0x80 + random_(0x80) : 0x0F);
        else byte(random_(256));
    }

    std::vector<uint8_t> rom_;
    Random random_{2026};
    size_t at_ = 0;
    unsigned count_ = 0;
};

}  // namespace nue::legacy::sm83::test
