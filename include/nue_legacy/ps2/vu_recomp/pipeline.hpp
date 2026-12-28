// What is on its way through a vector unit's pipelines between two pairs of a program, without the values: which registers are not there yet, which flags are not seen yet, when Q and P arrive. All of it depends on the
// path alone, never on the numbers, so nue_ps2_vu_recomp follows it while it translates; the run time does the same where a program leaves its translation (run_on.cpp). The rules are those of vu/timing.hpp.
//
//   const unsigned cycles = state.begin(i, arrivals);          the pair waits as the unit makes it wait, and what arrives meanwhile is listed
//   ... seen(state.mac), state.old_of(n), ...                   what the pair sees
//   state.execute(i);                                           and what it leaves
//
// Flags. MAC, the bits of status that stay, and the clip flags are lists of versions, the newest first: `mac`, `sticky` and `clip` have a bit for each of the last four cycles in which one changed (bit 0: the pair that
// began last). An instruction sees the last version of the list: number seen(mask), counted from 0. What stands behind it is old.
#pragma once

#include "nue_legacy/ps2/vu/decode.hpp"

#include <bit>
#include <cstdint>
#include <cstring>

namespace nue::legacy::ps2::vu_recomp {

using vu::Instruction;
using vu::Lower;
using vu::Operand;
using vu::RegisterSet;
using vu::Upper;

// What arrives while cycles pass, in its order
struct Arrival {
    enum Kind : uint8_t { quotient, elementary, sticky };        // Q with its bits of status; P; the divider's bits of an FSSET
    Kind kind = quotient;
    uint16_t bits = 0;                                           // sticky: 0x800 and 0x400
};
struct Arrivals {
    Arrival list[8];                                             // four FSSETs, Q and P are the most that can be on their way
    unsigned count = 0;
    void add(Arrival::Kind kind, uint16_t bits = 0) { list[count++] = {kind, bits}; }
    const Arrival* begin() const { return list; }
    const Arrival* end() const { return list + count; }
};

// How soon the program can ask for something, from a place on: in pairs, 1 for the next one, 255 for never. Whatever is there by then can be taken for there already, and states that differ in nothing else are the same.
struct Ahead {
    RegisterSet reads[3];                                        // what the next pair reads; the next two; the next three. Along every path
    uint8_t mac = 255, status = 255, clip = 255;                 // the next instruction that reads these flags
    uint8_t q = 255, p = 255;                                    // that reads Q or waits for it, or has to do with the divider's bits of status; that reads P or waits for it. The end of the program counts for both
    uint8_t end = 255;                                           // the last pair of the program
    uint16_t chains = 0;                                         // integer registers of which a conditional branch may still see an old value
};
// Nothing is known about what follows: a jump to somewhere else
inline constexpr Ahead kAnything = {{{{~0ull, ~0ull}, 0xFFFF}, {{~0ull, ~0ull}, 0xFFFF}, {{~0ull, ~0ull}, 0xFFFF}}, 1, 1, 1, 1, 1, 1, 0xFFFF};

inline constexpr uint16_t kNoSet = 0xFFFF;

struct Pipeline {
    RegisterSet written[3];                                      // by the pairs that began in this cycle, one before it and two before it
    uint8_t mac = 0, sticky = 0, clip = 0;
    uint8_t q = 0, p = 0;                                        // cycles until they arrive; 0: nothing is on its way
    uint8_t last = 0;                                            // cycles until the long pipeline is empty: the end of a program waits for it
    uint8_t chain = 0, chain_length = 0;                         // the last pairs, one in each cycle, all calculated this integer register: a branch sees the value from before the first of them, up to four
    bool kicked = false;                                         // the pair that began last was XGKICK: its packet begins with the next one
    uint16_t sets[4] = {kNoSet, kNoSet, kNoSet, kNoSet};         // FSSETs of the last four cycles, bits 0xC00 of each

    // From the pair that began last to the beginning of this one, if no packet holds it up
    unsigned cycles_to(const Instruction& i) const;
    // This pair begins. Returns how many cycles after the one before.
    unsigned begin(const Instruction& i, Arrivals& arrivals);
    // The number of the value that a conditional branch in this pair sees of integer register n, in the list of old values (0 is the one from before the last write); -1: the register as it is
    int old_of(unsigned n) const { return n != 0 && chain_length != 0 && chain == n ? chain_length - 1 : -1; }
    void execute(const Instruction& i);
    // Cycles in which no pair begins: a packet that holds the program up
    void wait(unsigned cycles, Arrivals& arrivals);
    // Takes for there what is there before anybody asks. The lists of flags get shorter: what is left of them are their first versions.
    void settle(const Ahead& ahead, Arrivals& arrivals);
    // The program is over: everything arrives. Returns how many cycles after its last pair it ends.
    unsigned finish(Arrivals& arrivals);

    friend bool operator==(const Pipeline& a, const Pipeline& b);

private:
    void pass(unsigned cycles, Arrivals& arrivals);
};

constexpr bool leaves_flags(Upper op) { return op >= Upper::add && op <= Upper::opmsub; }                   // MAC and status
constexpr bool sets_clip(const Instruction& i) { return i.upper == Upper::clip || i.lower == Lower::fcset; }
constexpr bool reads_mac(Lower op) { return op == Lower::fmeq || op == Lower::fmand || op == Lower::fmor; }
constexpr bool reads_status(Lower op) { return op == Lower::fseq || op == Lower::fsand || op == Lower::fsor; }
constexpr bool reads_clip(Lower op) { return op == Lower::fceq || op == Lower::fcand || op == Lower::fcor || op == Lower::fcget; }
constexpr unsigned seen(uint8_t mask) { return unsigned(std::popcount(mask)); }                             // the number of the version that an instruction sees
inline constexpr unsigned kVersions = 5, kOldValues = 4;                                                    // the most there can be: four that are not seen yet, and the one that is

// The instruction at a place as this unit executes it: what only unit 1 has is nothing on unit 0, and a half that is no instruction is nothing on both
Instruction understood(unsigned unit, uint32_t lower_word, uint32_t upper_word);
inline Instruction understood(unsigned unit, const uint8_t* code) {
    uint32_t words[2];
    std::memcpy(words, code, 8);
    return understood(unit, words[0], words[1]);
}

inline constexpr uint32_t kCodeBytes[2] = {0x1000, 0x4000}, kDataBytes[2] = {0x1000, 0x4000};               // of unit 0 and unit 1

}  // namespace nue::legacy::ps2::vu_recomp
