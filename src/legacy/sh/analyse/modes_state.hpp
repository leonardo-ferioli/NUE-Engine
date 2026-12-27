// What the analysis of FPSCR's modes knows at a place in a function: for each register a number, or what it is in terms of what the function was entered with, or at least the two bits that matter. Only bits 19 (PR) and
// 20 (SZ) of a value count, because all that is asked in the end is what those two are in FPSCR.
//
// Everything is relative to the entry of the function: "SZ is what it was, the other way round" is as good as a number, because the callers can put their own knowledge in its place (modes_whole.cpp).
#pragma once

#include "analyse/analysis_map.hpp"

#include <array>
#include <vector>

namespace nue::legacy::sh::recomp::modes {

using discovery::Instruction;
using discovery::Op;
using discovery::SectionMap;

// What a function is entered with: r0 to r15 by their numbers, and these.
enum Given : uint8_t { kFpscr = 16, kFpul = 17, kPr = 18, kGiven = 19 };
inline constexpr unsigned kPrBit = 0, kSzBit = 1;                  // of the pairs below: bit 19 + it of the value

struct Bit {
    enum : uint8_t { kNumber = 0xFE, kUnknown = 0xFF };
    uint8_t of = kUnknown;                   // kNumber; or the same bit of this thing that the function was entered with
    bool set = false;                        // of a number: its value. Otherwise: the opposite of it
    bool known() const { return of != kUnknown; }
    bool operator==(const Bit&) const = default;
};
Bit both(Bit a, Bit b);                      // a & b
Bit either(Bit a, Bit b);                    // a | b
Bit differ(Bit a, Bit b);                    // a ^ b
inline Bit opposite(Bit a) { if (a.known()) a.set = !a.set; return a; }

struct Word {
    enum Kind : uint8_t {
        unknown,
        number,                              // `value`
        given,                               // what `of` was at the entry + value + 4 * pairs if FPSCR.SZ was set at the entry: a push of a floating point register moves the stack by 4 or by 8
        bits                                 // nothing but the two bits
    } kind = unknown;
    uint8_t of = 0;
    int8_t pairs = 0;
    uint32_t value = 0;
    std::array<Bit, 2> bit{};
    bool operator==(const Word&) const = default;

    Bit at(unsigned which) const;            // kPrBit, kSzBit
    bool untouched(uint8_t what) const { return kind == given && of == what && value == 0 && pairs == 0; }
};
Word number(uint32_t v);
Word given(uint8_t what);
Word of_bits(Bit pr, Bit sz);

Word add(const Word& a, const Word& b);      // unknown unless one of them is a number
Word subtract(const Word& a, const Word& b);
Word logic(const Word& a, const Word& b, Bit (*bit)(Bit, Bit), uint32_t (*whole)(uint32_t, uint32_t));
Word and_words(const Word& a, const Word& b);
Word or_words(const Word& a, const Word& b);
Word xor_words(const Word& a, const Word& b);
// `a` further by the size of a move of a floating point register (4, or 8 with SZ) `times` 1 or -1. `sz`: what SZ is there.
Word further(const Word& a, Bit sz, int times);

// What a function keeps on its own stack: words, by where they are from r15 at the entry.
struct Slot { uint32_t value = 0; int8_t pairs = 0; Word word; bool operator==(const Slot&) const = default; };

struct State {
    std::array<Word, kGiven> r;
    std::vector<Slot> stack;

    Bit sz() const { return r[kFpscr].at(kSzBit); }
    // Memory. An address that is not known to be in the function's own stack is taken to be somewhere else.
    Word load(const Word& address) const;
    void store(const Word& address, const Word& value);
    void forget(const Word& address, unsigned bytes);
    void forget_below(const Word& stack_pointer);                // what a call may write over
};
State entered();                             // everything is what it was
State stranger();                            // the program comes from somewhere nobody saw

// What is common to both; true when `into` changed. `lost`, when it is not null, gets the numbers that are not known any more.
bool meet(Word* into, const Word& other, std::vector<uint32_t>* lost);
bool meet(State* into, const State& other, std::vector<uint32_t>* lost);

// `what`, which a function has in terms of its own entry, in the terms of whoever called it with `s`.
Word substitute(const Word& what, const State& s);

}  // namespace nue::legacy::sh::recomp::modes
