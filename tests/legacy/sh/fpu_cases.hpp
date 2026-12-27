// One small function for every instruction of the FPU, with every choice of registers that a translation can get wrong (different ones, twice the same, both banks, r0's index), and for each three ways to translate it. The
// maker of the guest writes them, and the test finds them again: both go through this list.
//
//   asks:    op ; rts ; nop                     nobody knows the mode: the code looks at FPSCR
//   slot:    rts ; op                           the same in a delay slot
//   known:   FPSCR.PR and SZ = `mode`, the rest as it is ; op ; rts ; nop        the tool sees the mode and writes one form. Changes r1 and r2
#pragma once

#include "asm/assembler.hpp"

#include <initializer_list>

namespace nue::legacy::sh::test {

struct FpuCase {
    enum Form : uint8_t { asks, slot, known } form = asks;
    Op op = Op::invalid;
    uint8_t n = 0, m = 0;                                        // the fields of the instruction
    uint32_t mode = 0, address = 0;
};
inline constexpr uint32_t kFpuCaseBytes = 32;

struct FpuFields { uint8_t n, m; };
inline std::vector<FpuFields> fields_of(Op op) {
    switch (op) {
        case Op::fmov_reg: case Op::fadd: case Op::fsub: case Op::fmul: case Op::fdiv: case Op::fmac: case Op::fcmp_eq: case Op::fcmp_gt:
            return {{4, 7}, {4, 4}, {0, 5}, {5, 0}, {15, 2}, {2, 15}, {6, 8}, {8, 2}, {7, 8}, {7, 9}, {14, 0}};
        case Op::fmov_load: case Op::fmov_load_inc: case Op::fmov_load_r0: return {{4, 4}, {7, 6}, {0, 4}, {15, 6}};                     // n: FR or a pair, m: the address
        case Op::fmov_store: case Op::fmov_store_dec: case Op::fmov_store_r0: return {{4, 4}, {6, 7}, {4, 0}, {6, 15}};
        case Op::fldi0: case Op::fldi1: case Op::fsts: case Op::fabs: case Op::fneg: case Op::fsqrt: case Op::float_: case Op::fsrra: return {{0, 0}, {5, 0}, {6, 0}, {14, 0}, {15, 0}};
        case Op::flds: case Op::ftrc: return {{0, 0}, {0, 5}, {0, 6}, {0, 14}, {0, 15}};
        case Op::fsca: case Op::fcnvsd: return {{0, 0}, {3, 0}, {7, 0}};
        case Op::fcnvds: return {{0, 0}, {0, 3}, {0, 7}};
        case Op::fipr: return {{0, 0}, {1, 0}, {0, 3}, {2, 1}, {3, 3}};
        case Op::ftrv: return {{0, 0}, {1, 0}, {3, 0}};
        case Op::lds_fpscr: case Op::lds_fpul: return {{0, 4}, {0, 9}};
        case Op::lds_l_fpscr: case Op::lds_l_fpul: return {{0, 4}, {0, 6}};
        case Op::sts_fpscr: case Op::sts_fpul: return {{4, 0}, {9, 0}};
        case Op::sts_l_fpscr: case Op::sts_l_fpul: return {{4, 0}, {6, 0}};
        default: return {{0, 0}};                                // frchg, fschg
    }
}

inline std::vector<FpuCase> all_fpu_cases(uint32_t begin) {
    std::vector<FpuCase> out;
    const auto add = [&](FpuCase::Form form, Op op, FpuFields f, uint32_t mode) { out.push_back({form, op, f.n, f.m, mode, begin + uint32_t(out.size()) * kFpuCaseBytes}); };
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const Op op = Op(o);
        const uint32_t flags = isa::row(op).flags;
        if (!(flags & isa::kFpu)) continue;
        for (const FpuFields& f : fields_of(op)) {
            add(FpuCase::asks, op, f, 0);
            add(FpuCase::slot, op, f, 0);
            if (flags & isa::kByPr) for (uint32_t mode : {0u, kFpscrPr}) add(FpuCase::known, op, f, mode);
            if (flags & isa::kBySz) for (uint32_t mode : {0u, kFpscrSz}) add(FpuCase::known, op, f, mode);
        }
    }
    return out;
}

inline Program fpu_cases_program(uint32_t begin, const std::string& name) {
    Assembler a(begin, Profile::sh4);
    std::vector<ProgramFunction> functions;
    for (const FpuCase& c : all_fpu_cases(begin)) {
        functions.push_back({"", 0, c.address, 0});
        if (c.form == FpuCase::known) {
            a.op(Op::sts_fpscr, r1);
            a.literal(~(kFpscrPr | kFpscrSz), r2); a.op(Op::and_, r1, r2);
            a.literal(c.mode, r2); a.op(Op::or_, r1, r2);
            a.op(Op::lds_fpscr, 0, r1);
        }
        if (c.form == FpuCase::slot) a.rts();
        a.op(c.op, c.n, c.m);
        if (c.form != FpuCase::slot) { a.rts(); a.nop(); }
        a.pool();
        while (a.here() - c.address < kFpuCaseBytes) a.nop();
    }
    Program out = a.program(name);
    out.functions = functions;
    out.entry = begin;
    return out;
}

}  // namespace nue::legacy::sh::test
