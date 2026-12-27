// The operation code map of the 68000 with its times, as the tables of the user's manual give them (section 8): one row for each instruction and size. It shares nothing with the processor, which knows words by nested
// switches and adds its time up access by access.
//
// Three numbers are what the chip does (the public suite) and not what the tables are quoted with: addq.w to an address register 8 (not 4), andi.l to a data register 16 (not 14), btst of an immediate 10 (not 8).
#pragma once

#include <cstdint>
#include <cstring>

namespace m68k_test {

// Groups of modes: a bit for each of Dn, An, (An), (An)+, -(An), d16(An), d8(An,Xn), xxx.w, xxx.l, d16(PC), d8(PC,Xn), #.
enum : unsigned {
    kEvery = 0xFFF, kDataOnly = 0xFFD, kInMemory = 0x1FC, kChangeable = 0x1FD, kControlOnly = 0x7E4,
};
constexpr int kNone = -1;

// Table 8-1: the clocks for the address and for fetching the operand.
constexpr int kShortTime[12] = {0, 0, 4, 4, 6, 8, 10, 8, 12, 8, 10, 4};                 // bytes and words
constexpr int kLongTime[12] = {0, 0, 8, 8, 10, 12, 14, 12, 16, 12, 14, 8};
// Tables 8-2 and 8-3: what a destination adds.
constexpr int kShortStore[9] = {4, 4, 8, 8, 8, 12, 14, 12, 16};
constexpr int kLongStore[9] = {4, 4, 12, 12, 12, 16, 18, 16, 20};
// Table 8-10. -1: not such a mode.
constexpr int kJmp[12] = {-1, -1, 8, -1, -1, 10, 14, 10, 12, 10, 14, -1};
constexpr int kJsr[12] = {-1, -1, 16, -1, -1, 18, 22, 18, 20, 18, 22, -1};
constexpr int kLea[12] = {-1, -1, 4, -1, -1, 8, 12, 8, 12, 8, 12, -1};
constexpr int kPea[12] = {-1, -1, 12, -1, -1, 16, 20, 16, 20, 16, 20, -1};
constexpr int kLoadMany[12] = {-1, -1, 12, 12, -1, 16, 18, 16, 20, 16, 18, -1};         // and 4 for each word
constexpr int kStoreMany[12] = {-1, -1, 8, -1, 8, 12, 14, 12, 16, -1, -1, -1};

enum class Time {
    plain,          // `d` for a data register, `a` for an address register, `memory` and table 8-1 for the rest; `d` alone when the row has no address
    immediate_d,    // the same, and an immediate operand costs `d` and table 8-1: long words that the processor adds in two steps
    table,          // the table alone, and `memory`
    count,          // shifts: `d` and 2 for each place
    set, branch, loop, move
};

struct Row {
    const char* pattern;            // sixteen places: 0 and 1, x for anything, m and r for the fields of an address
    unsigned modes;                 // 0: no address
    int bytes;                      // which column of table 8-1; 0: the operand has no size
    int d, a, memory;
    int words;                      // that the instruction has besides the first and the address
    Time time = Time::plain;
    const int* table = nullptr;
};

constexpr Row kRows[] = {
    // ---- immediate operands, bits, movep
    {"0000 0000 00mm mrrr", kChangeable, 1, 8, kNone, 12, 1}, {"0000 0000 01mm mrrr", kChangeable, 2, 8, kNone, 12, 1}, {"0000 0000 10mm mrrr", kChangeable, 4, 16, kNone, 20, 2},           // ori
    {"0000 0010 00mm mrrr", kChangeable, 1, 8, kNone, 12, 1}, {"0000 0010 01mm mrrr", kChangeable, 2, 8, kNone, 12, 1}, {"0000 0010 10mm mrrr", kChangeable, 4, 16, kNone, 20, 2},           // andi
    {"0000 0100 00mm mrrr", kChangeable, 1, 8, kNone, 12, 1}, {"0000 0100 01mm mrrr", kChangeable, 2, 8, kNone, 12, 1}, {"0000 0100 10mm mrrr", kChangeable, 4, 16, kNone, 20, 2},           // subi
    {"0000 0110 00mm mrrr", kChangeable, 1, 8, kNone, 12, 1}, {"0000 0110 01mm mrrr", kChangeable, 2, 8, kNone, 12, 1}, {"0000 0110 10mm mrrr", kChangeable, 4, 16, kNone, 20, 2},           // addi
    {"0000 1010 00mm mrrr", kChangeable, 1, 8, kNone, 12, 1}, {"0000 1010 01mm mrrr", kChangeable, 2, 8, kNone, 12, 1}, {"0000 1010 10mm mrrr", kChangeable, 4, 16, kNone, 20, 2},           // eori
    {"0000 1100 00mm mrrr", kChangeable, 1, 8, kNone, 8, 1}, {"0000 1100 01mm mrrr", kChangeable, 2, 8, kNone, 8, 1}, {"0000 1100 10mm mrrr", kChangeable, 4, 14, kNone, 12, 2},             // cmpi
    {"0000 0000 0x11 1100", 0, 0, 20, 0, 0, 1}, {"0000 0010 0x11 1100", 0, 0, 20, 0, 0, 1}, {"0000 1010 0x11 1100", 0, 0, 20, 0, 0, 1},                                                     // to ccr and sr
    {"0000 xxx1 00mm mrrr", kDataOnly & ~0x800u, 1, 6, kNone, 4, 0}, {"0000 xxx1 0011 1100", 0, 0, 10, 0, 0, 1},                                                                             // btst Dn, number 2
    {"0000 xxx1 01mm mrrr", kChangeable, 1, 6, kNone, 8, 0}, {"0000 xxx1 10mm mrrr", kChangeable, 1, 8, kNone, 8, 0}, {"0000 xxx1 11mm mrrr", kChangeable, 1, 6, kNone, 8, 0},               // bchg, bclr, bset
    {"0000 1000 00mm mrrr", kDataOnly & ~0x800u, 1, 10, kNone, 8, 1}, {"0000 1000 01mm mrrr", kChangeable, 1, 10, kNone, 12, 1},                                                             // the same with #2
    {"0000 1000 10mm mrrr", kChangeable, 1, 12, kNone, 12, 1}, {"0000 1000 11mm mrrr", kChangeable, 1, 10, kNone, 12, 1},
    {"0000 xxx1 x000 1xxx", 0, 0, 16, 0, 0, 1}, {"0000 xxx1 x100 1xxx", 0, 0, 24, 0, 0, 1},                                                                                                 // movep
    // ---- move
    {"0001 xxxx xxmm mrrr", kDataOnly, 1, 0, 0, 0, 0, Time::move}, {"0011 xxxx xxmm mrrr", kEvery, 2, 0, 0, 0, 0, Time::move}, {"0010 xxxx xxmm mrrr", kEvery, 4, 0, 0, 0, 0, Time::move},
    // ---- one operand
    {"0100 0000 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"0100 0000 01mm mrrr", kChangeable, 2, 4, kNone, 8, 0}, {"0100 0000 10mm mrrr", kChangeable, 4, 6, kNone, 12, 0},               // negx
    {"0100 0010 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"0100 0010 01mm mrrr", kChangeable, 2, 4, kNone, 8, 0}, {"0100 0010 10mm mrrr", kChangeable, 4, 6, kNone, 12, 0},               // clr
    {"0100 0100 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"0100 0100 01mm mrrr", kChangeable, 2, 4, kNone, 8, 0}, {"0100 0100 10mm mrrr", kChangeable, 4, 6, kNone, 12, 0},               // neg
    {"0100 0110 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"0100 0110 01mm mrrr", kChangeable, 2, 4, kNone, 8, 0}, {"0100 0110 10mm mrrr", kChangeable, 4, 6, kNone, 12, 0},               // not
    {"0100 0000 11mm mrrr", kChangeable, 2, 6, kNone, 8, 0}, {"0100 0100 11mm mrrr", kDataOnly, 2, 12, kNone, 12, 0}, {"0100 0110 11mm mrrr", kDataOnly, 2, 12, kNone, 12, 0},                // from sr, to ccr, to sr
    {"0100 1000 00mm mrrr", kChangeable, 1, 6, kNone, 8, 0}, {"0100 1010 11mm mrrr", kChangeable, 1, 4, kNone, 10, 0},                                                                         // nbcd, tas
    {"0100 1010 00mm mrrr", kChangeable, 1, 4, kNone, 4, 0}, {"0100 1010 01mm mrrr", kChangeable, 2, 4, kNone, 4, 0}, {"0100 1010 10mm mrrr", kChangeable, 4, 4, kNone, 4, 0},               // tst
    {"0100 1000 0100 0xxx", 0, 0, 4, 0, 0, 0}, {"0100 1000 1x00 0xxx", 0, 0, 4, 0, 0, 0},                                                                                                   // swap, ext
    // ---- addresses, many registers (one in the list)
    {"0100 xxx1 11mm mrrr", kControlOnly, 0, 0, 0, 0, 0, Time::table, kLea}, {"0100 1000 01mm mrrr", kControlOnly, 0, 0, 0, 0, 0, Time::table, kPea},
    {"0100 1110 11mm mrrr", kControlOnly, 0, 0, 0, 0, 0, Time::table, kJmp}, {"0100 1110 10mm mrrr", kControlOnly, 0, 0, 0, 0, 0, Time::table, kJsr},
    {"0100 1000 10mm mrrr", 0x1F4, 0, 0, 0, 4, 1, Time::table, kStoreMany}, {"0100 1000 11mm mrrr", 0x1F4, 0, 0, 0, 8, 1, Time::table, kStoreMany},
    {"0100 1100 10mm mrrr", 0x7EC, 0, 0, 0, 4, 1, Time::table, kLoadMany}, {"0100 1100 11mm mrrr", 0x7EC, 0, 0, 0, 8, 1, Time::table, kLoadMany},
    // ---- control
    {"0100 xxx1 10mm mrrr", kDataOnly, 2, 10, kNone, 10, 0},                                                                                                                                 // chk, within its bound
    {"0100 1110 0100 xxxx", 0, 0, 34, 0, 0, 0}, {"0100 1110 0101 0xxx", 0, 0, 16, 0, 0, 1}, {"0100 1110 0101 1xxx", 0, 0, 12, 0, 0, 0}, {"0100 1110 0110 xxxx", 0, 0, 4, 0, 0, 0},            // trap, link, unlk, usp
    {"0100 1110 0111 0000", 0, 0, 132, 0, 0, 0}, {"0100 1110 0111 0001", 0, 0, 4, 0, 0, 0}, {"0100 1110 0111 0010", 0, 0, 4, 0, 0, 1}, {"0100 1110 0111 0011", 0, 0, 20, 0, 0, 0},            // reset, nop, stop, rte
    {"0100 1110 0111 0101", 0, 0, 16, 0, 0, 0}, {"0100 1110 0111 0110", 0, 0, 4, 0, 0, 0}, {"0100 1110 0111 0111", 0, 0, 20, 0, 0, 0},                                                      // rts, trapv, rtr
    {"0101 xxxx 11mm mrrr", kChangeable, 1, 4, kNone, 8, 0, Time::set}, {"0101 xxxx 1100 1xxx", 0, 0, 0, 0, 0, 1, Time::loop}, {"0110 xxxx xxxx xxxx", 0, 0, 0, 0, 0, 0, Time::branch},
    // ---- short immediates
    {"0101 xxxx 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"0101 xxxx 01mm mrrr", kChangeable | 2, 2, 4, 8, 8, 0}, {"0101 xxxx 10mm mrrr", kChangeable | 2, 4, 8, 8, 12, 0},               // addq, subq
    {"0111 xxx0 xxxx xxxx", 0, 0, 4, 0, 0, 0},                                                                                                                                              // moveq
    // ---- two operands
    {"1000 xxx0 00mm mrrr", kDataOnly, 1, 4, kNone, 4, 0}, {"1000 xxx0 01mm mrrr", kDataOnly, 2, 4, kNone, 4, 0}, {"1000 xxx0 10mm mrrr", kDataOnly, 4, 8, kNone, 6, 0, Time::immediate_d},   // or
    {"1000 xxx1 00mm mrrr", kInMemory, 1, 0, 0, 8, 0}, {"1000 xxx1 01mm mrrr", kInMemory, 2, 0, 0, 8, 0}, {"1000 xxx1 10mm mrrr", kInMemory, 4, 0, 0, 12, 0},
    {"1100 xxx0 00mm mrrr", kDataOnly, 1, 4, kNone, 4, 0}, {"1100 xxx0 01mm mrrr", kDataOnly, 2, 4, kNone, 4, 0}, {"1100 xxx0 10mm mrrr", kDataOnly, 4, 8, kNone, 6, 0, Time::immediate_d},   // and
    {"1100 xxx1 00mm mrrr", kInMemory, 1, 0, 0, 8, 0}, {"1100 xxx1 01mm mrrr", kInMemory, 2, 0, 0, 8, 0}, {"1100 xxx1 10mm mrrr", kInMemory, 4, 0, 0, 12, 0},
    {"1001 xxx0 00mm mrrr", kDataOnly, 1, 4, kNone, 4, 0}, {"1001 xxx0 01mm mrrr", kEvery, 2, 4, 4, 4, 0}, {"1001 xxx0 10mm mrrr", kEvery, 4, 8, 8, 6, 0, Time::immediate_d},                 // sub
    {"1001 xxx1 00mm mrrr", kInMemory, 1, 0, 0, 8, 0}, {"1001 xxx1 01mm mrrr", kInMemory, 2, 0, 0, 8, 0}, {"1001 xxx1 10mm mrrr", kInMemory, 4, 0, 0, 12, 0},
    {"1101 xxx0 00mm mrrr", kDataOnly, 1, 4, kNone, 4, 0}, {"1101 xxx0 01mm mrrr", kEvery, 2, 4, 4, 4, 0}, {"1101 xxx0 10mm mrrr", kEvery, 4, 8, 8, 6, 0, Time::immediate_d},                 // add
    {"1101 xxx1 00mm mrrr", kInMemory, 1, 0, 0, 8, 0}, {"1101 xxx1 01mm mrrr", kInMemory, 2, 0, 0, 8, 0}, {"1101 xxx1 10mm mrrr", kInMemory, 4, 0, 0, 12, 0},
    {"1001 xxx0 11mm mrrr", kEvery, 2, 8, 8, 8, 0}, {"1001 xxx1 11mm mrrr", kEvery, 4, 8, 8, 6, 0, Time::immediate_d},                                                                       // suba
    {"1101 xxx0 11mm mrrr", kEvery, 2, 8, 8, 8, 0}, {"1101 xxx1 11mm mrrr", kEvery, 4, 8, 8, 6, 0, Time::immediate_d},                                                                       // adda
    {"1011 xxx0 11mm mrrr", kEvery, 2, 6, 6, 6, 0}, {"1011 xxx1 11mm mrrr", kEvery, 4, 6, 6, 6, 0},                                                                                         // cmpa
    {"1011 xxx0 00mm mrrr", kDataOnly, 1, 4, kNone, 4, 0}, {"1011 xxx0 01mm mrrr", kEvery, 2, 4, 4, 4, 0}, {"1011 xxx0 10mm mrrr", kEvery, 4, 6, 6, 6, 0},                                    // cmp
    {"1011 xxx1 00mm mrrr", kChangeable, 1, 4, kNone, 8, 0}, {"1011 xxx1 01mm mrrr", kChangeable, 2, 4, kNone, 8, 0}, {"1011 xxx1 10mm mrrr", kChangeable, 4, 8, kNone, 12, 0},               // eor
    // ---- between registers, or in memory with both counting
    {"1001 xxx1 0x00 0xxx", 0, 0, 4, 0, 0, 0}, {"1001 xxx1 1000 0xxx", 0, 0, 8, 0, 0, 0}, {"1001 xxx1 0x00 1xxx", 0, 0, 18, 0, 0, 0}, {"1001 xxx1 1000 1xxx", 0, 0, 30, 0, 0, 0},              // subx
    {"1101 xxx1 0x00 0xxx", 0, 0, 4, 0, 0, 0}, {"1101 xxx1 1000 0xxx", 0, 0, 8, 0, 0, 0}, {"1101 xxx1 0x00 1xxx", 0, 0, 18, 0, 0, 0}, {"1101 xxx1 1000 1xxx", 0, 0, 30, 0, 0, 0},              // addx
    {"1011 xxx1 0x00 1xxx", 0, 0, 12, 0, 0, 0}, {"1011 xxx1 1000 1xxx", 0, 0, 20, 0, 0, 0},                                                                                                 // cmpm
    {"1000 xxx1 0000 0xxx", 0, 0, 6, 0, 0, 0}, {"1000 xxx1 0000 1xxx", 0, 0, 18, 0, 0, 0}, {"1100 xxx1 0000 0xxx", 0, 0, 6, 0, 0, 0}, {"1100 xxx1 0000 1xxx", 0, 0, 18, 0, 0, 0},              // sbcd, abcd
    {"1100 xxx1 0100 xxxx", 0, 0, 6, 0, 0, 0}, {"1100 xxx1 1000 1xxx", 0, 0, 6, 0, 0, 0},                                                                                                   // exg
    // ---- products and quotients: of 2 and 2 here
    {"1100 xxx0 11mm mrrr", kDataOnly, 2, 40, kNone, 40, 0}, {"1100 xxx1 11mm mrrr", kDataOnly, 2, 42, kNone, 42, 0},                                                                       // mulu: 38 + 2 for one 1; muls: 38 + 2 for 01 and for 10
    {"1000 xxx0 11mm mrrr", kDataOnly, 2, 136, kNone, 136, 0}, {"1000 xxx1 11mm mrrr", kDataOnly, 2, 150, kNone, 150, 0},                                                                    // divu: 76 + 4 for each of 15 steps where nothing fits; divs: 120 + 2 for 15 zeros
    // ---- shifts
    {"1110 0xxx 11mm mrrr", kInMemory, 2, 0, 0, 8, 0}, {"1110 xxxx 0xxx xxxx", 0, 0, 6, 0, 0, 0, Time::count}, {"1110 xxxx 10xx xxxx", 0, 0, 8, 0, 0, 0, Time::count},
};

inline unsigned mode_index(unsigned word) { return (word >> 3 & 7) < 7 ? word >> 3 & 7 : 7 + (word & 7); }
inline int words_of(unsigned mode, int bytes) { return mode == 8 ? 2 : mode == 11 ? (bytes == 4 ? 2 : 1) : mode >= 5 ? 1 : 0; }

inline bool fits(const Row& row, unsigned word) {
    unsigned bit = 0x8000;
    for (const char* p = row.pattern; *p; ++p) {
        if (*p == ' ') continue;
        if ((*p == '0' && (word & bit)) || (*p == '1' && !(word & bit))) return false;
        bit >>= 1;
    }
    if (row.modes && !(row.modes >> mode_index(word) & 1)) return false;
    if (row.time == Time::move) {
        const unsigned to = (word >> 6 & 7) < 7 ? word >> 6 & 7 : 7 + (word >> 9 & 7);
        return to < 9 && !(to == 1 && row.bytes == 1);
    }
    return true;
}

}  // namespace m68k_test
