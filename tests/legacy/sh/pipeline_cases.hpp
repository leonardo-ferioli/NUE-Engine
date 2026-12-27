// One small function for every instruction that is not a jump, with every choice of registers that a translation can get wrong (different ones, twice the same, r0, r15), and once more in the delay slot of `rts`. The
// maker of the guest writes them, and the test finds them again: both go through this list.
//
//   plain:   op ; rts ; nop          slot:   rts ; op          16 bytes each, with a literal in the last four
#pragma once

#include "asm/assembler.hpp"

#include <set>
#include <utility>

namespace nue::legacy::sh::test {

struct Case {
    Op op = Op::invalid;
    uint8_t n = 0, m = 0;
    uint16_t raw = 0;
    uint32_t address = 0;
    bool slot = false;
};
inline constexpr uint32_t kCaseBytes = 16;

inline unsigned letters(const char* pattern, char letter) { unsigned n = 0; for (; *pattern; ++pattern) n += *pattern == letter || (letter == 'i' && *pattern == 'd'); return n; }
// Two halves, one below zero and one above, that no processor of the family has as an instruction: a number that looks like the beginning of a function would be tried as one.
inline uint32_t literal_of_case(uint32_t address) {
    const uint32_t k = address / kCaseBytes, below = 0xF00F | (k & 0xFF) << 4, above = k & 0xF00;
    return k & 1 ? below << 16 | above : above << 16 | below;
}

inline std::vector<Case> all_cases(Profile p, uint32_t begin) {
    static constexpr uint8_t registers[][2] = {{3, 6}, {4, 4}, {0, 5}, {7, 0}, {0, 0}, {15, 2}, {9, 15}};              // n, m
    std::vector<Case> out;
    std::set<std::pair<uint16_t, bool>> seen;
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const Op op = Op(o);
        const isa::Row& row = isa::row(op);
        if (row.level > (p == Profile::sh4 ? 4 : 2) || (row.flags & (isa::kBranch | isa::kFpu))) continue;                  // floating point has a test of its own
        if (op == Op::trapa || op == Op::sleep || op == Op::pref) continue;                                                 // the host's: test_pipeline.hpp
        const bool relative = (row.flags & isa::kPcRelative) != 0;
        const unsigned n_bits = letters(row.pattern, 'n'), m_bits = letters(row.pattern, 'm'), raw_bits = letters(row.pattern, 'i');
        std::vector<unsigned> numbers = {0};
        if (raw_bits == 8) numbers = {0, 1, 0x7F, 0x80, 0xFF};
        if (raw_bits == 4) numbers = {0, 1, 15};
        for (const bool slot : {false, true}) {
            if (slot && ((row.flags & isa::kNotInSlot) || (relative && p == Profile::sh4))) continue;
            if (relative && !slot) numbers = {op == Op::mov_w_pc ? 4u : 2u};                                               // the literal of the case
            if (relative && slot) numbers = {0, 2};                                                                         // wherever the return address says
            for (const auto& r : registers) for (unsigned raw : numbers) {
                Case c;
                c.op = op;
                c.n = uint8_t(n_bits ? r[0] & ((1u << n_bits) - 1) : 0);
                c.m = uint8_t(m_bits ? r[1] & ((1u << m_bits) - 1) : 0);
                c.raw = uint16_t(raw);
                c.slot = slot;
                if (!seen.insert({isa::encode(op, c.n, c.m, raw), slot}).second) continue;
                c.address = begin + uint32_t(out.size()) * kCaseBytes;
                out.push_back(c);
            }
        }
    }
    return out;
}

inline Program cases_program(Profile p, uint32_t begin, const std::string& name) {
    Assembler a(begin, p);
    Program out;
    std::vector<ProgramFunction> functions;
    for (const Case& c : all_cases(p, begin)) {
        functions.push_back({"", 0, c.address, 0});
        if (c.slot) a.rts();
        a.op(c.op, c.n, c.m, c.raw);
        if (!c.slot) { a.rts(); a.nop(); }
        while (a.here() - c.address < kCaseBytes - 4) a.nop();
        a.word(literal_of_case(c.address));
    }
    out = a.program(name);
    out.functions = functions;
    out.entry = begin;
    return out;
}

}  // namespace nue::legacy::sh::test
