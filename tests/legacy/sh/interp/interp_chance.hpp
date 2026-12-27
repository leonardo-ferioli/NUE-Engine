// Programs put together by chance, for test_guests_chance.cpp: what compilers do with all instructions at once. Functions c0, c1 ... of loops, jumps forward over a few instructions, one way or the other, returns in the middle,
// calls and tail calls to functions further on, any instruction in any slot, pointers that walk, products of memory, registers kept on the stack, writes of SR, and on the SH-4 floating point in changing modes.
// They end: a loop counts in r9 or r13, which nothing else writes, and a function only calls later ones of its group, never in a loop. Nobody calls the first of a group.
//
// The test gives them: r8 = memory, 0x400 bytes on both sides of it; GBR = r8 + 0x80; r15 = a stack; everything else is anything. r0 to r7, r12 and r14 are written by chance; r10 and r11 walk.
#pragma once

#include "interp_random.hpp"
#include "pipeline_cases.hpp"

namespace nue::legacy::sh::test {

inline constexpr unsigned kChanceGroups = 12, kChanceInGroup = 5, kChanceFunctions = kChanceGroups * kChanceInGroup;

class ChanceWriter {
public:
    ChanceWriter(uint32_t address, Profile p, uint32_t seed) : a(address, p), sh4_(p == Profile::sh4), chance_(seed) {}

    Program write(const std::string& name) {
        for (unsigned f = 0; f < kChanceFunctions; ++f) begins_.push_back(a.label());
        for (unsigned f = 0; f < kChanceFunctions; ++f) {
            a.bind(begins_[f]);
            a.function("c" + std::to_string(f));
            a.push_pr();
            uint32_t reach = a.here();
            for (unsigned pieces = 3 + chance_.below(5); pieces; --pieces) {
                piece(f);
                if (a.here() - reach < 500) continue;            // literals must not be too far away: some here, with a jump over them
                const auto over = a.label();
                a.bra(over);
                one();
                a.pool();
                a.bind(over);
                reach = a.here();
            }
            leave(f);
            a.pool();
        }
        return a.program(name);
    }

private:
    Assembler a;
    const bool sh4_;
    Chance chance_;
    std::vector<Assembler::Label> begins_;

    bool one_in(uint32_t n) { return chance_.below(n) == 0; }
    Reg data() { static constexpr Reg all[] = {r0, r1, r2, r3, r4, r5, r6, r7, r12, r14}; return all[chance_.below(10)]; }
    unsigned width() { return 8u << chance_.below(3); }
    template <size_t N> Op any(const Op (&ops)[N]) { return ops[chance_.below(uint32_t(N))]; }

    void piece(unsigned f) {
        switch (chance_.below(sh4_ ? 10 : 9)) {
            case 0: case 1: straight(3 + chance_.below(8)); break;
            case 2: skip(); break;
            case 3: either(); break;
            case 4: case 5: loop(false); break;
            case 6: call(f); break;
            case 7: walk(); break;
            case 8: if (one_in(2)) leave_early(); else constant(); break;
            default: mode(); break;
        }
    }

    // ---- control
    void compare() {
        static constexpr Op two[] = {Op::cmp_eq, Op::cmp_hs, Op::cmp_ge, Op::cmp_hi, Op::cmp_gt, Op::cmp_str, Op::tst};
        static constexpr Op one[] = {Op::cmp_pl, Op::cmp_pz, Op::dt, Op::shlr, Op::rotcl};
        if (one_in(3)) a.op(any(one), data()); else a.op(any(two), data(), data());
    }
    void branch(Assembler::Label to) {
        if (one_in(2)) { if (one_in(2)) a.bt(to); else a.bf(to); return; }
        if (one_in(2)) a.bt_s(to); else a.bf_s(to);
        one();
    }
    void straight(unsigned count) { while (count--) one(); }
    void skip() {
        const auto over = a.label();
        compare();
        branch(over);
        straight(1 + chance_.below(5));
        a.bind(over);
    }
    void either() {
        const auto other = a.label(), end = a.label();
        compare();
        branch(other);
        straight(1 + chance_.below(4));
        a.bra(end);
        one();
        a.bind(other);
        straight(1 + chance_.below(4));
        a.bind(end);
    }
    void loop(bool inner) {
        const Reg counter = inner ? r13 : r9;
        a.mov(int(1 + chance_.below(5)), counter);
        const auto again = a.bound();
        straight(1 + chance_.below(5));
        if (one_in(3)) skip();
        if (!inner && one_in(4)) loop(true);
        if (one_in(3)) walk();
        a.dt(counter);
        if (one_in(3)) { a.bf(again); return; }
        a.bf_s(again);
        one();
    }
    int further(unsigned f) { const unsigned in_group = f % kChanceInGroup; return in_group + 1 < kChanceInGroup ? int(f + 1 + chance_.below(kChanceInGroup - in_group - 1)) : -1; }
    void call(unsigned f) {
        const int to = further(f);
        if (to < 0) return straight(3);
        if (one_in(2)) { a.bsr(begins_[size_t(to)]); one(); return; }
        const Reg by = data();
        a.literal(begins_[size_t(to)], by);
        a.jsr(by);
        one();
    }
    void leave_early() {
        const auto on = a.label();
        compare();
        branch(on);
        a.pop_pr();
        a.rts();
        one();
        a.bind(on);
    }
    void leave(unsigned f) {
        const int to = one_in(4) ? further(f) : -1;
        const Reg by = data();
        const bool far = one_in(2);
        if (to >= 0 && far) a.literal(begins_[size_t(to)], by);
        a.pop_pr();
        if (to < 0) a.rts();
        else if (far) a.jmp(by);
        else a.bra(begins_[size_t(to)]);
        one();
    }

    // ---- several instructions that belong together
    void constant() { a.literal(literal_of_case(chance_.bits()), data()); one(); }
    void walk() {                                                // one width for all of it: the addresses stay aligned
        const unsigned bits = width();
        a.mov(r8, r10);
        a.mov(r8, r11);
        a.add(int(4 * chance_.below(16)), r11);
        for (unsigned count = 1 + chance_.below(5); count; --count) {
            switch (chance_.below(8)) {
                case 0: a.load_inc(bits, r10, data()); break;
                case 1: a.store_dec(bits, data(), r11); break;
                case 2: if (bits != 8) a.op(bits == 16 ? Op::mac_w : Op::mac_l, r10, one_in(4) ? r10 : r11); else one(); break;
                case 3: a.mov(int(4 * chance_.below(24)), r0); a.load_r0(bits, r8, data()); break;
                case 4: a.mov(int(4 * chance_.below(24)), r0); a.store_r0(bits, data(), r8); break;
                case 5: {
                    static constexpr Op bytes[] = {Op::and_b_gbr, Op::or_b_gbr, Op::xor_b_gbr, Op::tst_b_gbr};
                    a.mov(int(chance_.below(100)), r0);
                    a.op(any(bytes), 0, 0, chance_.below(256));
                    break;
                }
                case 6: a.push(data()); one(); a.pop(data()); break;
                default: a.op(Op::sts_l_macl, r15); a.op(Op::stc_l_gbr, r15); one(); a.op(Op::ldc_l_gbr, 0, r15); a.op(Op::lds_l_mach, 0, r15); break;
            }
        }
    }
    void mode() {
        const Reg by = data();
        switch (chance_.below(4)) {
            case 0: a.literal(0x00040000u | chance_.below(2) | chance_.below(8) << 19, by); a.op(Op::lds_fpscr, 0, by); break;                // PR, SZ, FR
            case 1: a.op(Op::fschg); break;
            case 2: a.op(Op::frchg); break;
            default: a.op(Op::sts_l_fpscr, r15); a.op(Op::fschg); straight(3); a.op(Op::lds_l_fpscr, 0, r15); break;
        }
        a.mov(r8, r10);
        a.op(Op::fmov_load_inc, chance_.below(16), r10);
        floating();
        a.op(Op::fmov_store_dec, r10, chance_.below(16));
        a.op(Op::fmov_load_inc, chance_.below(16), r10);
        a.mov(int(8 * chance_.below(8)), r0);
        if (one_in(2)) a.op(Op::fmov_load_r0, chance_.below(16), r8); else a.op(Op::fmov_store_r0, r8, chance_.below(16));
    }

    // ---- any one instruction that can stand in a slot
    void one() {
        const uint32_t kind = chance_.below(sh4_ ? 14 : 10);
        if (kind < 4) return two_registers();
        if (kind < 6) return one_register();
        if (kind == 6) return with_number();
        if (kind < 9) return in_memory();
        if (kind == 9) return special();
        floating();
    }
    void two_registers() {
        static constexpr Op ops[] = {Op::mov_reg, Op::swap_b, Op::swap_w, Op::xtrct, Op::exts_b, Op::exts_w, Op::extu_b, Op::extu_w, Op::add, Op::addc, Op::addv, Op::sub, Op::subc, Op::subv, Op::neg, Op::negc,
                                     Op::cmp_eq, Op::cmp_hs, Op::cmp_ge, Op::cmp_hi, Op::cmp_gt, Op::cmp_str, Op::tst, Op::and_, Op::or_, Op::xor_, Op::not_, Op::div0s, Op::div1, Op::div1, Op::mul_l, Op::muls_w,
                                     Op::mulu_w, Op::dmuls_l, Op::dmulu_l, Op::shad, Op::shld};
        a.op(ops[chance_.below(uint32_t(sizeof ops / sizeof ops[0]) - (sh4_ ? 0 : 2))], data(), data());
    }
    void one_register() {
        static constexpr Op ops[] = {Op::movt, Op::dt, Op::cmp_pl, Op::cmp_pz, Op::shll, Op::shal, Op::shlr, Op::shar, Op::rotl, Op::rotr, Op::rotcl, Op::rotcr, Op::shll2, Op::shll8, Op::shll16, Op::shlr2, Op::shlr8,
                                     Op::shlr16, Op::sts_mach, Op::sts_macl, Op::sts_pr, Op::stc_sr, Op::stc_gbr, Op::stc_vbr};
        a.op(any(ops), data());
    }
    void with_number() {
        static constexpr Op ops[] = {Op::cmp_eq_imm, Op::and_imm, Op::or_imm, Op::xor_imm, Op::tst_imm};
        if (one_in(2)) a.op(any(ops), 0, 0, chance_.below(256));
        else a.op(one_in(2) ? Op::mov_imm : Op::add_imm, data(), 0, chance_.below(256));
    }
    void in_memory() {
        static constexpr Op at_loads[] = {Op::mov_b_load, Op::mov_w_load, Op::mov_l_load}, at_stores[] = {Op::mov_b_store, Op::mov_w_store, Op::mov_l_store};
        static constexpr Op short_loads[] = {Op::mov_b_load_disp, Op::mov_w_load_disp}, short_stores[] = {Op::mov_b_store_disp, Op::mov_w_store_disp};
        static constexpr Op global[] = {Op::mov_b_load_gbr, Op::mov_w_load_gbr, Op::mov_l_load_gbr, Op::mov_b_store_gbr, Op::mov_w_store_gbr, Op::mov_l_store_gbr};
        switch (chance_.below(8)) {
            case 0: a.op(any(at_loads), data(), r8); break;
            case 1: a.op(any(at_stores), r8, data()); break;
            case 2: a.op(any(short_loads), 0, r8, chance_.below(16)); break;
            case 3: a.op(any(short_stores), r8, 0, chance_.below(16)); break;
            case 4: a.op(Op::mov_l_load_disp, data(), r8, chance_.below(16)); break;
            case 5: a.op(Op::mov_l_store_disp, r8, data(), chance_.below(16)); break;
            case 6: a.op(any(global), 0, 0, chance_.below(64)); break;
            default: a.op(Op::tas_b, r8); break;
        }
    }
    void special() {
        static constexpr Op alone[] = {Op::clrt, Op::sett, Op::clrmac, Op::div0u, Op::nop, Op::clrs, Op::sets};
        switch (chance_.below(4)) {
            case 0: a.op(one_in(2) ? Op::lds_mach : Op::lds_macl, 0, data()); break;
            case 1: a.op(Op::ldc_sr, 0, data()); break;          // the other bank, S, a checkpoint
            default: a.op(alone[chance_.below(sh4_ ? 7 : 5)]); break;
        }
    }
    void floating() {
        static constexpr Op two[] = {Op::fmov_reg, Op::fadd, Op::fsub, Op::fmul, Op::fdiv, Op::fmac, Op::fcmp_eq, Op::fcmp_gt};
        static constexpr Op into[] = {Op::fldi0, Op::fldi1, Op::fsts, Op::fabs, Op::fneg, Op::fsqrt, Op::float_, Op::fsrra};
        switch (chance_.below(10)) {
            case 0: case 1: case 2: case 3: a.op(any(two), chance_.below(16), chance_.below(16)); break;
            case 4: case 5: a.op(any(into), chance_.below(16)); break;
            case 6: a.op(one_in(2) ? Op::flds : Op::ftrc, 0, chance_.below(16)); break;
            case 7: if (one_in(2)) a.op(Op::fmov_load, chance_.below(16), r8); else a.op(Op::fmov_store, r8, chance_.below(16)); break;
            case 8:
                switch (chance_.below(5)) {
                    case 0: a.op(Op::fipr, chance_.below(4), chance_.below(4)); break;
                    case 1: a.op(Op::ftrv, chance_.below(4)); break;
                    case 2: a.op(Op::fsca, chance_.below(8)); break;
                    case 3: a.op(Op::fcnvds, 0, chance_.below(8)); break;
                    default: a.op(Op::fcnvsd, chance_.below(8)); break;
                }
                break;
            default: if (one_in(2)) a.op(Op::sts_fpul, data()); else a.op(Op::lds_fpul, 0, data()); break;
        }
    }
};

}  // namespace nue::legacy::sh::test
