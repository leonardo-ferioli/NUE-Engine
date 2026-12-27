// Memory for a 68000 that remembers what was done to it, and a small assembler: an instruction is its word and an operand, written as the manual does.
#pragma once

#include "nue_legacy/m68k/m68k.hpp"
#include "nue_test.h"

#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

namespace m68k_test {

using namespace nue::legacy::m68k;

enum : uint16_t { C = 1, V = 2, Z = 4, N = 8, X = 16 };

struct Access {
    char kind;                                                     // r, w
    uint32_t address;
    unsigned bytes;
    uint32_t value;
    bool operator==(const Access&) const = default;
};

// 2 MiB that repeat.
struct Memory : Bus {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(kSize);
    std::vector<Access> log;
    bool logs = false;
    static constexpr uint32_t kSize = 0x200000;

    uint8_t& at(uint32_t address) { return bytes[address % kSize]; }
    uint32_t get(uint32_t address, unsigned size) {
        uint32_t value = 0;
        for (unsigned i = 0; i < size; ++i) value = value << 8 | at(address + i);
        return value;
    }
    void put(uint32_t address, uint32_t value, unsigned size) {
        for (unsigned i = 0; i < size; ++i) at(address + i) = uint8_t(value >> 8 * (size - 1 - i));
    }
    void words(uint32_t address, const std::vector<uint16_t>& list) {
        for (uint16_t word : list) { put(address, word, 2); address += 2; }
    }
    void vector(unsigned number, uint32_t address) { put(number * 4, address, 4); }

    uint8_t read8(uint32_t address) override { return uint8_t(note('r', address, 1, get(address, 1))); }
    uint16_t read16(uint32_t address) override { return uint16_t(note('r', address, 2, get(address, 2))); }
    void write8(uint32_t address, uint8_t value) override { put(address, note('w', address, 1, value), 1); }
    void write16(uint32_t address, uint16_t value) override { put(address, note('w', address, 2, value), 2); }

private:
    uint32_t note(char kind, uint32_t address, unsigned size, uint32_t value) {
        CHECK(address <= 0xFFFFFF && (size == 1 || !(address & 1)));
        if (logs) log.push_back({kind, address, size, value});
        return value;
    }
};

// An effective address: six bits and the words behind the instruction.
struct Ea { unsigned bits; std::vector<uint16_t> words; };
inline Ea d(unsigned r) { return {r, {}}; }
inline Ea a(unsigned r) { return {0x08 | r, {}}; }
inline Ea at(unsigned r) { return {0x10 | r, {}}; }                                                                                      // (An)
inline Ea after(unsigned r) { return {0x18 | r, {}}; }                                                                                   // (An)+
inline Ea before(unsigned r) { return {0x20 | r, {}}; }                                                                                  // -(An)
inline Ea at(unsigned r, int displacement) { return {0x28 | r, {uint16_t(displacement)}}; }                                             // d16(An)
// d8(An,Xn): `index` 0 to 7 is a data register, 8 to 15 an address register; `whole`: Xn.l
inline uint16_t index_word(unsigned index, bool whole, int displacement) { return uint16_t(index << 12 | (whole ? 0x800 : 0) | (displacement & 0xFF)); }
inline Ea at(unsigned r, unsigned index, bool whole, int displacement) { return {0x30 | r, {index_word(index, whole, displacement)}}; }
inline Ea shorter(uint32_t address) { return {0x38, {uint16_t(address)}}; }                                                              // xxx.w
inline Ea longer(uint32_t address) { return {0x39, {uint16_t(address >> 16), uint16_t(address)}}; }                                      // xxx.l
inline Ea counter(int displacement) { return {0x3A, {uint16_t(displacement)}}; }                                                         // d16(PC): from its own word
inline Ea counter(unsigned index, bool whole, int displacement) { return {0x3B, {index_word(index, whole, displacement)}}; }
inline Ea number(uint32_t value, unsigned size) {                                                                                       // #value
    if (size == 4) return {0x3C, {uint16_t(value >> 16), uint16_t(value)}};
    return {0x3C, {uint16_t(size == 1 ? value & 0xFF : value)}};
}

using Words = std::vector<uint16_t>;
inline Words operator+(Words left, const Words& right) { left.insert(left.end(), right.begin(), right.end()); return left; }

inline Words op(unsigned word, const Ea& ea, const Words& between = {}) { return Words{uint16_t(word | ea.bits)} + between + ea.words; }
inline unsigned bits_of(unsigned size) { return size == 1 ? 0x00 : size == 2 ? 0x40 : 0x80; }                                            // the size field of most instructions
inline Words move(unsigned size, const Ea& from, const Ea& to) {
    const unsigned word = (size == 1 ? 0x1000 : size == 2 ? 0x3000 : 0x2000) | (to.bits & 7) << 9 | (to.bits & 0x38) << 3 | from.bits;
    return Words{uint16_t(word)} + from.words + to.words;
}

// A processor with a program at 0x1000, a supervisor's stack that ends at 0x8000, a user's at 0x7000, and vectors that lead to 0x4000 + 16 * number, where there is nothing but `bra *`.
constexpr uint32_t kCode = 0x1000, kStack = 0x8000, kUserStack = 0x7000;
constexpr uint32_t handler(unsigned vector) { return 0x4000 + 16 * vector; }

struct Machine {
    Memory memory;
    M68000 cpu{memory};
    Registers r;

    Machine() {
        for (unsigned i = 0; i < 64; ++i) {
            memory.vector(i, handler(i));
            memory.words(handler(i), {0x60FE});
        }
        r.pc = kCode;
        r.sr = 0x2700;
        r.a[7] = r.ssp = kStack;
        r.usp = kUserStack;
    }
    // Runs `count` instructions (or exceptions) from the registers `r` and leaves the new ones there. Returns the clocks.
    int run(const Words& program, int count = 1) {
        memory.words(kCode, program);
        cpu.set_registers(r);
        int clocks = 0;
        for (int i = 0; i < count; ++i) clocks += cpu.run(1);
        r = cpu.registers();
        return clocks;
    }
    void user() {
        r.sr &= 0xDFFF;
        r.a[7] = r.usp;
    }
};

}  // namespace m68k_test
