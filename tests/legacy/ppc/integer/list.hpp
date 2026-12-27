// The instructions of the integer tests, for the program that writes the guest and for the one that runs it. Each becomes a function of two words: itself and blr.
#pragma once
#include "integer/known.hpp"

#include <initializer_list>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kIntegerCode = 0x80003100;
inline uint32_t integer_function(size_t n) { return kIntegerCode + uint32_t(n) * 8; }

inline std::vector<uint32_t> integer_words(Cpu cpu) {
    using tool::Op;
    std::vector<uint32_t> words;
    const tool::Profile& p = tool::profile(cpu);
    const auto add = [&](Op op, std::initializer_list<int32_t> operands, uint32_t modifiers = 0) {
        if (p.has(tool::info(op).ext)) words.push_back(tool::encode(op, operands, modifiers));
    };
    const auto every = [&](Op op, std::initializer_list<int32_t> operands) {                     // with and without `o` and `.`, as far as the instruction has them
        for (uint32_t m = 0; m < 4; ++m) if ((m & tool::info(op).modifiers) == m) add(op, operands, m);
    };

    // three registers: all different, the result over an operand, one operand twice, one register for all, r0 as an operand like any other
    for (const Op op : {Op::add, Op::addc, Op::adde, Op::subf, Op::subfc, Op::subfe, Op::mullw, Op::mulhw, Op::mulhwu, Op::divw, Op::divwu, Op::mulld, Op::mulhd, Op::mulhdu,
             Op::divd, Op::divdu, Op::and_, Op::andc, Op::or_, Op::orc, Op::xor_, Op::nand, Op::nor, Op::eqv, Op::slw, Op::srw, Op::sraw, Op::sld, Op::srd, Op::srad}) {
        every(op, {3, 4, 5});
        every(op, {4, 4, 5});
        every(op, {5, 4, 5});
        every(op, {3, 4, 4});
        every(op, {3, 3, 3});
        every(op, {3, 0, 5});
        every(op, {0, 4, 5});
    }
    for (const Op op : {Op::neg, Op::addme, Op::addze, Op::subfme, Op::subfze, Op::extsb, Op::extsh, Op::extsw, Op::cntlzw, Op::cntlzd}) {
        every(op, {3, 4});
        every(op, {4, 4});
        every(op, {3, 0});
    }
    // immediates: r0 is the number 0 for addi and addis and a register for the others
    for (const Op op : {Op::addi, Op::addis, Op::addic, Op::addic_rc, Op::subfic, Op::mulli})
        for (const int32_t v : {0, 1, -1, 0x7FFF, -0x8000, 0x1234}) { add(op, {3, 4, v}); add(op, {4, 4, v}); add(op, {3, 0, v}); }
    for (const Op op : {Op::andi_rc, Op::andis_rc, Op::ori, Op::oris, Op::xori, Op::xoris})
        for (const int32_t v : {0, 1, 0x8000, 0xFFFF, 0x1234}) { add(op, {3, 4, v}); add(op, {4, 4, v}); add(op, {3, 0, v}); }
    add(Op::ori, {0, 0, 0});                                            // nop
    add(Op::or_, {1, 1, 1});                                            // hints about the priority of a thread
    add(Op::or_, {31, 31, 31});

    // comparisons into every kind of field; L is ignored by a processor without doublewords
    for (const int32_t field : {0, 1, 7})
        for (const int32_t l : {0, 1}) {
            for (const Op op : {Op::cmp, Op::cmpl}) { add(op, {field, l, 4, 5}); add(op, {field, l, 0, 4}); }
            for (const int32_t v : {0, 1, -1, 0x7FFF, -0x8000}) { add(Op::cmpi, {field, l, 4, v}); add(Op::cmpli, {field, l, 4, v & 0xFFFF}); }
        }
    // bits of the condition register: apart, in one field, the result over an operand, one bit twice (crclr, crset, crmove, crnot), one bit for all
    for (const Op op : {Op::crand, Op::crandc, Op::creqv, Op::crnand, Op::crnor, Op::cror, Op::crorc, Op::crxor}) {
        add(op, {0, 5, 10});
        add(op, {31, 30, 29});
        add(op, {4, 4, 7});
        add(op, {7, 4, 7});
        add(op, {6, 9, 9});
        add(op, {6, 6, 6});
    }
    add(Op::mcrf, {0, 7});
    add(Op::mcrf, {6, 1});
    add(Op::mcrf, {2, 2});
    for (const int32_t field : {0, 3, 7}) add(Op::mcrxr, {field});
    add(Op::mfcr, {3});
    add(Op::mfcr, {31});
    for (const int32_t mask : {0xFF, 0x80, 0x01, 0x38, 0x00, 0xA5}) { add(Op::mtcrf, {mask, 4}); add(Op::mtcrf, {mask, 0}); }
    for (int32_t n = 0; n < 8; ++n) { add(Op::mfocrf, {3, 0x80 >> n}); add(Op::mtocrf, {0x80 >> n, 4}); }

    // rotates: masks that go forward and round, amounts at the ends, and every shape that is printed as something simpler
    uint32_t turn = 0;
    for (const int32_t n : {0, 1, 7, 16, 24, 31})
        for (const int32_t first : {0, 1, 7, 16, 24, 31})
            for (const int32_t last : {0, 1, 7, 16, 24, 31}) {
                const uint32_t rc = ++turn & 1 ? uint32_t(tool::kRc) : 0u;
                add(Op::rlwinm, {3, 4, n, first, last}, rc);
                add(Op::rlwimi, {3, 4, n, first, last}, rc);
                if (n < 2) add(Op::rlwnm, {3, 4, 5, first, last}, n ? uint32_t(tool::kRc) : 0u);
            }
    for (const int32_t n : {1, 5, 8, 13, 31}) {
        add(Op::rlwinm, {3, 4, n, 0, 31 - n});                          // slwi
        add(Op::rlwinm, {4, 4, 32 - n, n, 31});                         // srwi
        add(Op::rlwinm, {4, 4, 0, n, 31});                              // clrlwi
        add(Op::rlwinm, {4, 4, 0, 0, 31 - n});                          // clrrwi
        add(Op::rlwinm, {3, 4, n, 0, 31});                              // rotlwi
        add(Op::rlwinm, {3, 4, n, 32 - n, 31});                         // the top n bits
        add(Op::rlwinm, {3, 0, n, 4, 31 - n});
        add(Op::rlwimi, {4, 4, 32 - n, n, 31});                         // srwi into itself
        add(Op::rlwimi, {3, 4, n, 0, 31 - n});
    }
    for (const int32_t n : {0, 1, 4, 15, 31}) { every(Op::srawi, {3, 4, n}); every(Op::srawi, {4, 4, n}); }

    for (const int32_t n : {0, 1, 8, 31, 32, 40, 63})
        for (const int32_t bit : {0, 1, 8, 31, 32, 40, 63}) {
            const uint32_t rc = ++turn & 1 ? uint32_t(tool::kRc) : 0u;
            for (const Op op : {Op::rldicl, Op::rldicr, Op::rldic, Op::rldimi}) add(op, {3, 4, n, bit}, rc);
        }
    for (const int32_t bit : {0, 1, 31, 32, 63}) { every(Op::rldcl, {3, 4, 5, bit}); every(Op::rldcr, {3, 4, 5, bit}); }
    for (const int32_t n : {1, 12, 32, 48}) {
        add(Op::rldicr, {3, 4, n, 63 - n});                             // sldi
        add(Op::rldicl, {4, 4, 64 - n, n});                             // srdi
        add(Op::rldicl, {4, 4, 0, n});                                  // clrldi
        add(Op::rldimi, {4, 4, n, 0});
    }
    for (const int32_t n : {0, 1, 31, 32, 63}) { every(Op::sradi, {3, 4, n}); every(Op::sradi, {4, 4, n}); }

    for (const Known& k : known_results()) if (k.cell == p.mode64) words.push_back(k.word);
    return words;
}

}  // namespace nue::legacy::ppc::test
