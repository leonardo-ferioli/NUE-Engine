// The instructions of the floating-point tests, for the program that writes the guest and for the ones that run it. Each word becomes a function of two: itself and blr.
// The arithmetic comes first, then what works on FPSCR.
#pragma once
#include "isa/isa.hpp"

#include <initializer_list>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kFloatCode = 0x80003100;
inline uint32_t float_function(size_t n) { return kFloatCode + uint32_t(n) * 8; }

struct FloatWords {
    std::vector<uint32_t> words;
    size_t status = 0;                                                  // from here on FPSCR

    explicit FloatWords(Cpu cpu) : p_(tool::profile(cpu)) {
        using tool::Op;
        // The result apart from the operands, over each of them, and one register for all.
        for (const Op op : {Op::fadd, Op::fadds, Op::fsub, Op::fsubs, Op::fmul, Op::fmuls, Op::fdiv, Op::fdivs}) { both(op, {3, 4, 5}); both(op, {4, 4, 5}); both(op, {5, 4, 5}); add(op, {3, 3, 3}); }
        for (const Op op : {Op::fmadd, Op::fmadds, Op::fmsub, Op::fmsubs, Op::fnmadd, Op::fnmadds, Op::fnmsub, Op::fnmsubs, Op::fsel}) {
            both(op, {3, 4, 5, 6});
            add(op, {4, 4, 5, 6});
            add(op, {5, 4, 5, 6});
            add(op, {6, 4, 5, 6});
            add(op, {3, 3, 3, 3});
        }
        for (const Op op : {Op::fsqrt, Op::fsqrts, Op::frsp, Op::fctiw, Op::fctiwz, Op::fctid, Op::fctidz, Op::fcfid, Op::fmr, Op::fneg, Op::fabs, Op::fnabs}) { both(op, {3, 4}); both(op, {4, 4}); }
        if (cpu != Cpu::Cell) for (const Op op : {Op::fres, Op::frsqrte}) { both(op, {3, 4}); both(op, {4, 4}); }
        for (const Op op : {Op::fcmpu, Op::fcmpo}) { add(op, {0, 4, 5}); add(op, {1, 4, 5}); add(op, {7, 5, 4}); add(op, {6, 4, 4}); }
        add(Op::fadd, {31, 0, 30});                                     // the ends of the file, and f0 is a register like any other
        add(Op::fmadds, {0, 31, 0, 30});

        status = words.size();
        both(Op::mffs, {3});
        for (const int32_t fm : {0xFF, 0x80, 0x01, 0x42, 0x08, 0x00, 0x24}) both(Op::mtfsf, {fm, 4});
        for (int32_t field = 0; field < 8; ++field)
            for (const int32_t v : {0, 1, 2, 3, 4, 8, 15}) add(Op::mtfsfi, {field, v}, field == v ? uint32_t(tool::kRc) : 0u);
        for (int32_t bit = 0; bit < 32; ++bit) { both(Op::mtfsb0, {bit}); both(Op::mtfsb1, {bit}); }
        for (int32_t field = 0; field < 8; ++field) add(Op::mcrfs, {7 - field, field});
    }

private:
    void add(tool::Op op, std::initializer_list<int32_t> operands, uint32_t modifiers = 0) { if (p_.has(tool::info(op).ext)) words.push_back(tool::encode(op, operands, modifiers)); }
    void both(tool::Op op, std::initializer_list<int32_t> operands) { add(op, operands); add(op, operands, tool::kRc); }
    const tool::Profile& p_;
};

}  // namespace nue::legacy::ppc::test
