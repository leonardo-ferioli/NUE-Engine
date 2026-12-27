// The loads and stores of the memory tests, for the program that writes the guest and for the ones that run it. Each becomes a function of two words: itself and blr.
#pragma once
#include "isa/isa.hpp"

#include <initializer_list>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kMemoryCode = 0x80003100, kIncrement = 0x80002000;      // kIncrement: u32 increment(u32* counter), with a reservation
inline constexpr int32_t kLowAddress = 0x2000, kHighAddress = -0x7F00;             // what the forms with rA = 0 reach: 0x00002000 and 0xFFFF8100
inline uint32_t memory_function(size_t n) { return kMemoryCode + uint32_t(n) * 8; }

inline std::vector<uint32_t> memory_words(Cpu cpu) {
    using tool::Op;
    std::vector<uint32_t> words;
    const tool::Profile& p = tool::profile(cpu);
    const auto add = [&](Op op, std::initializer_list<int32_t> operands) { if (p.has(tool::info(op).ext)) words.push_back(tool::encode(op, operands)); };

    // With a displacement: near, at both ends of its range, the value in the address's register, register 0 on either side.
    for (const Op op : {Op::lbz, Op::lhz, Op::lha, Op::lwz, Op::lfs, Op::lfd, Op::stb, Op::sth, Op::stw, Op::stfs, Op::stfd, Op::lbzu, Op::lhzu, Op::lhau, Op::lwzu, Op::lfsu, Op::lfdu, Op::stbu,
             Op::sthu, Op::stwu, Op::stfsu, Op::stfdu}) {
        for (const int32_t d : {0, 1, -1, 4, -32, 0x7FFF, -0x8000}) add(op, {3, d, 4});
        add(op, {4, 8, 4});
        add(op, {0, 8, 4});
        add(op, {31, 8, 1});
    }
    for (const Op op : {Op::ld, Op::lwa, Op::std, Op::ldu, Op::stdu}) {
        for (const int32_t d : {0, 4, -4, 8, 0x7FFC, -0x8000}) add(op, {3, d, 4});
        add(op, {4, 8, 4});
        add(op, {0, 8, 4});
    }
    for (const Op op : {Op::lbz, Op::lhz, Op::lha, Op::lwz, Op::lfs, Op::lfd, Op::stb, Op::sth, Op::stw, Op::stfs, Op::stfd, Op::ld, Op::lwa, Op::std})
        for (const int32_t d : {kLowAddress, kHighAddress}) add(op, {3, d, 0});
    for (const Op op : {Op::lwzu, Op::stwu, Op::lfsu, Op::ldu, Op::stdu}) add(op, {3, 8, 0});      // here r0 is a register

    // With a second register.
    for (const Op op : {Op::lbzx, Op::lhzx, Op::lhax, Op::lwzx, Op::lwax, Op::ldx, Op::lhbrx, Op::lwbrx, Op::ldbrx, Op::lfsx, Op::lfdx, Op::stbx, Op::sthx, Op::stwx, Op::stdx, Op::sthbrx,
             Op::stwbrx, Op::stdbrx, Op::stfsx, Op::stfdx, Op::stfiwx, Op::lbzux, Op::lhzux, Op::lhaux, Op::lwzux, Op::lwaux, Op::ldux, Op::lfsux, Op::lfdux, Op::stbux, Op::sthux, Op::stwux,
             Op::stdux, Op::stfsux, Op::stfdux}) {
        add(op, {3, 4, 5});
        add(op, {3, 0, 5});
        add(op, {4, 4, 5});
        add(op, {5, 4, 5});
        add(op, {0, 4, 5});
        add(op, {3, 4, 0});
    }

    // Several registers. In two of them the address's own register is loaded as well.
    for (const Op op : {Op::lmw, Op::stmw}) { add(op, {31, 0, 4}); add(op, {29, -8, 4}); add(op, {14, 0x7FFF, 1}); add(op, {3, 4, 4}); add(op, {0, 0, 4}); add(op, {30, kLowAddress, 0}); }
    for (const Op op : {Op::lswi, Op::stswi}) {
        for (const int32_t bytes : {1, 2, 3, 4, 5, 7, 8, 9, 12, 31, 0}) add(op, {5, 4, bytes});
        add(op, {30, 4, 15});                                           // r30, r31, r0, r1
        add(op, {4, 4, 6});
        add(op, {6, 0, 8});                                             // from address 0
    }
    for (const Op op : {Op::lswx, Op::stswx}) { add(op, {5, 4, 3}); add(op, {5, 0, 3}); add(op, {30, 4, 3}); add(op, {3, 4, 3}); }

    for (const Op op : {Op::dcbz, Op::dcbzl}) { add(op, {4, 5}); add(op, {0, 5}); }

    // Tested apart from the model (reservations in run.cpp).
    for (const Op op : {Op::lwarx, Op::ldarx, Op::stwcx_rc, Op::stdcx_rc}) { add(op, {6, 4, 5}); add(op, {6, 0, 5}); }
    return words;
}

}  // namespace nue::legacy::ppc::test
