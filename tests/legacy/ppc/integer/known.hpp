// Results that somebody worked out by hand, most of them where the two kinds of processor part ways or where a translation goes wrong easily. They stand apart from
// reference.hpp, so that a misreading of the architecture that got into both the recompiler and the model is still found.
//
// r3 is 0x1111111111111111 before, r4 and r5 are the operands, CR is 0.
#pragma once
#include "isa/isa.hpp"

#include <vector>

namespace nue::legacy::ppc::test {

struct Known {
    bool cell;                                                          // or the 750 family
    uint32_t word;
    uint64_t r4, r5;
    uint32_t xer;
    uint64_t r3;                                                        // afterwards. Of the 750 family the low word counts
    uint32_t cr0, xer_after;                                            // LT 8, GT 4, EQ 2, SO 1
};

inline std::vector<Known> known_results() {
    using tool::encode;
    using tool::kOe;
    using tool::kRc;
    using tool::Op;
    constexpr uint32_t so = 0x80000000u, ov = 0x40000000u, ca = 0x20000000u;
    constexpr bool cell = true, gekko = false;
    constexpr uint64_t minus = ~uint64_t(0), lowest = uint64_t(1) << 63, highest = lowest - 1;
    const uint32_t add_rc = encode(Op::add, {3, 4, 5}, kRc), addo_rc = encode(Op::add, {3, 4, 5}, kOe | kRc), inc = encode(Op::addic_rc, {3, 4, 1});
    return {
        // a carry out of bit 32 is one for the 750 and none for the Cell, and 0x80000000 is negative or not
        {gekko, inc, 0xFFFFFFFF, 0, 0, 0, 2, ca},
        {cell, inc, 0xFFFFFFFF, 0, 0, 0x100000000, 4, 0},
        {cell, inc, minus, 0, 0, 0, 2, ca},
        {gekko, add_rc, 0x7FFFFFFF, 1, 0, 0x80000000, 8, 0},
        {cell, add_rc, 0x7FFFFFFF, 1, 0, 0x80000000, 4, 0},
        {gekko, addo_rc, 0x7FFFFFFF, 1, 0, 0x80000000, 9, so | ov},
        {cell, addo_rc, 0x7FFFFFFF, 1, 0, 0x80000000, 4, 0},
        {cell, addo_rc, highest, 1, 0, lowest, 9, so | ov},
        {gekko, addo_rc, 0xFFFFFFFF, 1, so | ov, 0, 3, so},             // OV goes, SO stays
        {gekko, encode(Op::andis_rc, {3, 4, 0x8000}), 0x80000000, 0, 0, 0x80000000, 8, 0},
        {cell, encode(Op::andis_rc, {3, 4, 0x8000}), 0x80000000, 0, 0, 0x80000000, 4, 0},
        {gekko, encode(Op::subfic, {3, 4, 5}), 3, 0, 0, 2, 0, ca},
        {gekko, encode(Op::subfic, {3, 4, 5}), 6, 0, ca, 0xFFFFFFFF, 0, 0},
        {cell, encode(Op::subfic, {3, 4, 5}), 0x100000005, 0, ca, 0xFFFFFFFF00000000, 0, 0},      // its low words alone would give a carry

        // carries in and out
        {gekko, encode(Op::subfc, {3, 4, 5}), 3, 5, 0, 2, 0, ca},
        {gekko, encode(Op::subfc, {3, 4, 5}), 5, 3, ca, 0xFFFFFFFE, 0, 0},
        {gekko, encode(Op::subfe, {3, 4, 5}), 3, 5, 0, 1, 0, ca},
        {gekko, encode(Op::subfe, {3, 4, 4}), 0x1234, 0, ca, 0, 0, ca},
        {gekko, encode(Op::subfe, {3, 4, 4}), 0x1234, 0, 0, 0xFFFFFFFF, 0, 0},
        {cell, encode(Op::subfe, {3, 4, 4}), 0x1234, 0, 0, minus, 0, 0},
        {gekko, encode(Op::adde, {3, 4, 5}), 0xFFFFFFFF, 0, ca, 0, 0, ca},
        {cell, encode(Op::adde, {3, 4, 5}), 0xFFFFFFFF, 0, ca, 0x100000000, 0, 0},
        {gekko, encode(Op::addme, {3, 4}), 0, 0, 0, 0xFFFFFFFF, 0, 0},
        {gekko, encode(Op::addme, {3, 4}), 0, 0, ca, 0, 0, ca},
        {gekko, encode(Op::addze, {3, 4}), 0xFFFFFFFF, 0, ca, 0, 0, ca},
        {cell, encode(Op::addze, {3, 4}), 0xFFFFFFFF, 0, ca, 0x100000000, 0, 0},
        {cell, encode(Op::addze, {3, 4}), minus, 0, ca, 0, 0, ca},
        {gekko, encode(Op::subfze, {3, 4}), 0, 0, ca, 0, 0, ca},
        {gekko, encode(Op::neg, {3, 4}, kOe), 0x80000000, 0, 0, 0x80000000, 0, so | ov},
        {cell, encode(Op::neg, {3, 4}, kOe), 0x80000000, 0, 0, 0xFFFFFFFF80000000, 0, 0},
        {cell, encode(Op::neg, {3, 4}, kOe), lowest, 0, 0, lowest, 0, so | ov},

        // products
        {gekko, encode(Op::mulhw, {3, 4, 5}), 0xFFFFFFFF, 1, 0, 0xFFFFFFFF, 0, 0},
        {cell, encode(Op::mulhw, {3, 4, 5}), 0xFFFFFFFF, 1, 0, minus, 0, 0},
        {gekko, encode(Op::mulhwu, {3, 4, 5}), 0xFFFFFFFF, 0xFFFFFFFF, 0, 0xFFFFFFFE, 0, 0},
        {gekko, encode(Op::mullw, {3, 4, 5}, kOe), 0x10000, 0x10000, 0, 0, 0, so | ov},
        {gekko, encode(Op::mullw, {3, 4, 5}, kRc), 0x7FFFFFFF, 2, 0, 0xFFFFFFFE, 8, 0},
        {cell, encode(Op::mullw, {3, 4, 5}, kRc), 0x7FFFFFFF, 2, 0, 0xFFFFFFFE, 4, 0},
        {cell, encode(Op::mullw, {3, 4, 5}, kOe), 0x7FFFFFFF, 2, 0, 0xFFFFFFFE, 0, so | ov},
        {cell, encode(Op::mulhd, {3, 4, 5}), uint64_t(1) << 32, uint64_t(1) << 33, 0, 2, 0, 0},
        {cell, encode(Op::mulhd, {3, 4, 5}), minus, 1, 0, minus, 0, 0},
        {cell, encode(Op::mulhdu, {3, 4, 5}), minus, minus, 0, minus - 1, 0, 0},
        {cell, encode(Op::mulld, {3, 4, 5}, kOe), lowest, 2, 0, 0, 0, so | ov},
        {cell, encode(Op::mulli, {3, 4, -2}), 0x100000003, 0, 0, 0xFFFFFFFDFFFFFFFA, 0, 0},

        // quotients, and what has none
        {gekko, encode(Op::divw, {3, 4, 5}), 7, 0xFFFFFFFE, 0, 0xFFFFFFFD, 0, 0},
        {gekko, encode(Op::divw, {3, 4, 5}), 0xFFFFFFF9, 0, 0, 0xFFFFFFFF, 0, 0},
        {gekko, encode(Op::divw, {3, 4, 5}), 7, 0, 0, 0, 0, 0},
        {gekko, encode(Op::divw, {3, 4, 5}, kOe), 0x80000000, 0xFFFFFFFF, 0, 0xFFFFFFFF, 0, so | ov},
        {gekko, encode(Op::divwu, {3, 4, 5}), 0xFFFFFFFF, 2, 0, 0x7FFFFFFF, 0, 0},
        {gekko, encode(Op::divwu, {3, 4, 5}, kOe), 0xFFFFFFFF, 0, 0, 0, 0, so | ov},
        {cell, encode(Op::divw, {3, 4, 5}), 7, 0xFFFFFFFE, 0, 0xFFFFFFFD, 0, 0},
        {cell, encode(Op::divw, {3, 4, 5}, kOe), 0x80000000, minus, 0, 0, 0, so | ov},
        {cell, encode(Op::divd, {3, 4, 5}), 0 - uint64_t(7), 2, 0, 0 - uint64_t(3), 0, 0},
        {cell, encode(Op::divd, {3, 4, 5}, kOe), lowest, minus, 0, 0, 0, so | ov},
        {cell, encode(Op::divdu, {3, 4, 5}), minus, 0, 0, 0, 0, 0},

        // shifts by more than there is
        {gekko, encode(Op::sraw, {3, 4, 5}), 0x80000000, 32, 0, 0xFFFFFFFF, 0, ca},
        {gekko, encode(Op::srawi, {3, 4, 1}, kRc), 0xFFFFFFFD, 0, 0, 0xFFFFFFFE, 8, ca},
        {gekko, encode(Op::srawi, {3, 4, 4}), 0xFFFFFFF0, 0, ca, 0xFFFFFFFF, 0, 0},
        {gekko, encode(Op::slw, {3, 4, 5}), 5, 32, 0, 0, 0, 0},
        {gekko, encode(Op::slw, {3, 4, 5}), 5, 64, 0, 5, 0, 0},
        {gekko, encode(Op::srw, {3, 4, 5}), 0x80000000, 63, 0, 0, 0, 0},
        {cell, encode(Op::sraw, {3, 4, 5}), 0x80000000, 32, 0, minus, 0, ca},
        {cell, encode(Op::srad, {3, 4, 5}), lowest, 64, 0, minus, 0, ca},
        {cell, encode(Op::srad, {3, 4, 5}), lowest, 63, ca, minus, 0, 0},
        {cell, encode(Op::sld, {3, 4, 5}), 5, 64, 0, 0, 0, 0},
        {cell, encode(Op::sld, {3, 4, 5}), 5, 128, 0, 5, 0, 0},

        // rotates with masks
        {gekko, encode(Op::rlwinm, {3, 4, 0, 31, 0}, kRc), 0x80000001, 0, 0, 0x80000001, 8, 0},
        {cell, encode(Op::rlwinm, {3, 4, 0, 31, 0}), 0x80000001, 0, 0, 0x8000000180000001, 0, 0},     // a mask that goes round lets the upper copy through
        {gekko, encode(Op::rlwinm, {3, 4, 31, 1, 31}), 0x80000001, 0, 0, 0x40000000, 0, 0},
        {gekko, encode(Op::rlwimi, {3, 4, 8, 16, 23}), 0xAB, 0, 0, 0x1111AB11, 0, 0},
        {cell, encode(Op::rlwimi, {3, 4, 8, 16, 23}), 0xAB, 0, 0, 0x111111111111AB11, 0, 0},
        {gekko, encode(Op::rlwnm, {3, 4, 5, 24, 31}), 0x12345678, 8, 0, 0x12, 0, 0},
        {cell, encode(Op::rldicl, {3, 4, 32, 32}), 0x1234567800000000, 0, 0, 0x12345678, 0, 0},
        {cell, encode(Op::rldicr, {3, 4, 32, 31}), 0x12345678, 0, 0, 0x1234567800000000, 0, 0},
        {cell, encode(Op::rldimi, {3, 4, 32, 0}), 0x12345678, 0, 0, 0x1234567811111111, 0, 0},
        {cell, encode(Op::rldic, {3, 4, 4, 28}), minus, 0, 0, 0xFFFFFFFF0, 0, 0},

        // the rest
        {gekko, encode(Op::cntlzw, {3, 4}), 0, 0, 0, 32, 0, 0},
        {gekko, encode(Op::cntlzw, {3, 4}), 0x00010000, 0, 0, 15, 0, 0},
        {cell, encode(Op::cntlzw, {3, 4}), 0xFFFFFFFF00000001, 0, 0, 31, 0, 0},
        {cell, encode(Op::cntlzd, {3, 4}, kRc), 0, 0, so, 64, 5, so},
        {gekko, encode(Op::extsb, {3, 4}, kRc), 0x80, 0, 0, 0xFFFFFF80, 8, 0},
        {cell, encode(Op::extsw, {3, 4}), 0x80000000, 0, 0, 0xFFFFFFFF80000000, 0, 0},
        {cell, encode(Op::addis, {3, 0, -0x8000}), 0, 0, 0, 0xFFFFFFFF80000000, 0, 0},
        {gekko, encode(Op::mcrxr, {0}), 0, 0, so | ca | 0x11, 0x11111111, 10, 0x11},
    };
}

}  // namespace nue::legacy::ppc::test
