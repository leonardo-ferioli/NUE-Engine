// The instructions of the paired-single tests, for the program that writes the guest and for the ones that run it. Each word becomes a function of two: itself and blr.
#pragma once
#include "isa/isa.hpp"

#include <initializer_list>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kPairedCode = 0x80003100;
inline uint32_t paired_function(size_t n) { return kPairedCode + uint32_t(n) * 8; }

inline std::vector<uint32_t> paired_words() {
    using tool::Op;
    std::vector<uint32_t> words;
    const auto add = [&](Op op, std::initializer_list<int32_t> operands, uint32_t modifiers = 0) { words.push_back(tool::encode(op, operands, modifiers)); };
    const auto both = [&](Op op, std::initializer_list<int32_t> operands) { add(op, operands); add(op, operands, tool::kRc); };
    // The result apart from the operands, over each of them, and one register for all.
    for (const Op op : {Op::ps_madd, Op::ps_madds0, Op::ps_madds1, Op::ps_msub, Op::ps_nmadd, Op::ps_nmsub, Op::ps_sum0, Op::ps_sum1, Op::ps_sel}) {
        both(op, {3, 4, 5, 6});
        add(op, {4, 4, 5, 6});
        add(op, {5, 4, 5, 6});
        add(op, {6, 4, 5, 6});
        add(op, {3, 3, 3, 3});
    }
    for (const Op op : {Op::ps_add, Op::ps_sub, Op::ps_mul, Op::ps_muls0, Op::ps_muls1, Op::ps_div, Op::ps_merge00, Op::ps_merge01, Op::ps_merge10, Op::ps_merge11}) {
        both(op, {3, 4, 5});
        add(op, {4, 4, 5});
        add(op, {5, 4, 5});
        add(op, {3, 3, 3});
    }
    for (const Op op : {Op::ps_res, Op::ps_rsqrte, Op::ps_neg, Op::ps_abs, Op::ps_nabs, Op::ps_mr}) { both(op, {3, 4}); add(op, {4, 4}); }
    for (const Op op : {Op::ps_cmpu0, Op::ps_cmpo0, Op::ps_cmpu1, Op::ps_cmpo1}) { add(op, {0, 4, 5}); add(op, {1, 4, 5}); add(op, {7, 5, 4}); add(op, {5, 4, 4}); }
    add(Op::ps_madds0, {31, 0, 30, 1});                                 // the ends of the file, and f0 is a register like any other
    add(Op::ps_merge10, {0, 31, 0});
    return words;
}

}  // namespace nue::legacy::ppc::test
