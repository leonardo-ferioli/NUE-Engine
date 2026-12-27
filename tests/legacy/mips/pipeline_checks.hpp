// What the functions of pipeline_parts.hpp must give, for any machine that runs them. The hardware's answers are quoted from ps2autotests (the .expected files of the programs named there; ISC, copyright (c) 2014
// ps2autotests project contributors); the rest follows from the source of each function.
#pragma once

#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

namespace nue::legacy::mips::test {

template <class Machine> void check_basics(Machine& m) {
    const uint32_t values = m.address_of_data(m.kData);
    int32_t total = 0;
    for (int32_t k = 0; k < 10; ++k) {
        m.template write<uint32_t>(values + 4 * uint32_t(k), uint32_t(k * k * 1000 - 7000));
        total += k * k * 1000 - 7000;
    }
    CHECK_EQ(m.template call<int32_t>("sum", values, 10), total);
    CHECK_EQ(m.template call<int32_t>("sum", values, 1), -7000);
    set32(m.ctx.r[16], 0x5A5A);
    CHECK_EQ(m.template call<int32_t>("chain", 100, 20), 146);
    CHECK_EQ(lo32(m.ctx.r[16]), 0x5A5Au);                                // s0 is given back
    CHECK_EQ(m.template call<uint32_t>("triangle", 1u), 1u);
    CHECK_EQ(m.template call<uint32_t>("triangle", 100u), 5050u);
    CHECK_EQ(m.template call<int32_t>("apply", m["add3"], 5, 6), 14);
    CHECK_EQ(m.template call<int32_t>("tail", 5, 6), 15);
    CHECK_EQ(m.template call<int32_t>("leap", m["add3"], 5, 6), 14);
    CHECK_EQ(m.template call<int32_t>("hop", m["add3"], 5, 6), 14);
    CHECK_EQ(m.template call<int32_t>("home_by_another_way", 20), 43);
    CHECK_EQ(m.template call<int32_t>("first", 5), 30);
    CHECK_EQ(m.template call<int32_t>("second", 5), 10);
    set32(m.ctx.r[2], 0);
    CHECK_EQ(m.template call<int32_t>("ping", 2000000), 4000000);        // jumps between functions use no host stack
    const int32_t picked[] = {10, 21, 10, 43, -1, -1};
    for (uint32_t n = 0; n < 6; ++n) CHECK_EQ(m.template call<int32_t>("pick", n), picked[n]);
    CHECK_EQ(m.template call<int32_t>("pick", 0xFFFFFFFFu), -1);
    CHECK_EQ(m.calls_to_nowhere, 0u);
    CHECK(m.untranslated.empty());
}

template <class Machine> void check_delay_slots(Machine& m) {
    CHECK_EQ(m.call("slot_changes_condition", 0), 10u);
    CHECK_EQ(lo32(m.ctx.r[3]), 1u);
    CHECK_EQ(m.call("slot_changes_condition", 5), 20u);
    CHECK_EQ(lo32(m.ctx.r[3]), 6u);
    CHECK_EQ(m.call("slot_is_a_label", 1), 6u);
    CHECK_EQ(m.call("slot_is_a_label", 0), 106u);
    CHECK_EQ(m.call("slot_reads_ra"), m["slot_reads_ra"] + 12);
    CHECK_EQ(m.call("where_am_i"), m["where_am_i"] + 12);
    CHECK_EQ(m.call("link_not_taken"), 16u);
    CHECK_EQ(lo32(m.ctx.r[3]), 1u);
}

// branchdelay.expected: "jal: ra order: 00000002", "jalr: ra order: 00000002", "jalr: rs/rd match: 00000002", "jalr: clobber rs: 00000002", "bltzal: ra order: 00000002", ..., "jalr: non-ra order: 00000001"
template <class Machine> void check_recorded_delay_slots(Machine& m, bool likely) {
    for (const char* name : {"jal_order", "jalr_order", "jalr_same", "jalr_clobber", "bltzal_order", "bgezal_order"}) CHECK_EQ(m.call(name), 2u);
    if (likely) for (const char* name : {"bltzall_order", "bgezall_order"}) CHECK_EQ(m.call(name), 2u);
    CHECK_EQ(m.call("jalr_other"), m["jalr_other"] + 24);                // "jalr: non-ra": the address of the target, which follows the slot
    CHECK_EQ(m.call("jalr_other_order"), 1u);
}

template <class Machine> void check_load_delays(Machine& m) {
    const uint32_t data = m.address_of_data(m.kData), again = data + 64;
    m.template write<uint32_t>(data, 0x13371337);
    m.template write<uint32_t>(data + 4, 0x89ABCDEF);
    m.template write<uint32_t>(again, 0x600DF00D);
    m.template write<uint32_t>(0, 0x0BADCAFE);
    // iop/lsudelay.expected: "lb 0: 00000000", "lw 0: 00000000", "lb 1: 11223344", "lw 1: 11223344", "lb 2: 00000037", "lw 2: 13371337", "lw then branch: 2"
    CHECK_EQ(m.call("lb_0", data), 0u);
    CHECK_EQ(m.call("lw_0", data), 0u);
    CHECK_EQ(m.call("lb_1", data), 0x11223344u);
    CHECK_EQ(m.call("lw_1", data), 0x11223344u);
    CHECK_EQ(m.call("lb_2", data), 0x37u);
    CHECK_EQ(m.call("lw_2", data), 0x13371337u);
    CHECK_EQ(m.call("lw_branch", data), 2u);

    CHECK_EQ(m.call("two_loads", data), 0x11223344u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x89ABCDEFu);
    CHECK_EQ(m.call("late_base", data, again), 0x600DF00Du);
    CHECK_EQ(m.call("two_registers", data), 0x13371337u + 7);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x0BADCAFEu);
    CHECK_EQ(m.call("late_return", data), 77u);
    CHECK_EQ(m.call("late_pair", data + 1), 0x11223344u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0xEF133713u);
    CHECK_EQ(m.call("late_at_a_label", data, 0), 11u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x13371337u);
    CHECK_EQ(m.call("late_at_a_label", data, 1), 11u);
    CHECK_EQ(lo32(m.ctx.r[3]), 1u);
    CHECK_EQ(m.call("load_in_slot", data, 0), 21u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x13371337u);
    CHECK_EQ(m.call("load_in_slot", data, 1), 42u);
    CHECK_EQ(lo32(m.ctx.r[3]), 2 * 0x13371337u);
    for (uint32_t k = 0; k < 8; ++k) m.template write<uint32_t>(again + 4 * k, 1u << k);
    CHECK_EQ(m.call("load_in_loop", again, 1), 1000u);
    CHECK_EQ(m.call("load_in_loop", again, 2), 2000u);
    CHECK_EQ(m.call("load_in_loop", again, 3), 2001u);
    CHECK_EQ(m.call("load_in_loop", again, 6), 2000u + 1 + 2 + 4 + 8);
    CHECK_EQ(m.call("load_and_branch", data, 5), 0x13371337u);
}

struct Quotient { uint32_t a, b, hi, lo; };
template <class Machine> void check_quotient(Machine& m, const char* name, const Quotient& q) {
    CHECK_EQ(m.call(name, q.a, q.b), q.lo);
    CHECK_EQ(lo32(m.ctx.r[3]), q.hi);
}
// Lines of iop/muldiv.expected; cpu/ee/muldiv.expected has the same low words for the same operands.
template <class Machine> void check_signed_division(Machine& m) {
    const Quotient quotients[] = {
        {0, 0, 0, 0xFFFFFFFF}, {0, 1, 0, 0}, {1, 0, 1, 0xFFFFFFFF}, {53, 2, 1, 0x1A}, {53, 0, 0x35, 0xFFFFFFFF}, {0xFFFFFFFF, 1, 0, 0xFFFFFFFF}, {1, 0xFFFFFFFF, 0, 0xFFFFFFFF}, {0xFFFFFFFF, 0, 0xFFFFFFFF, 1},
        {uint32_t(-53), 0, 0xFFFFFFCB, 1}, {0xFFFFFFFF, 0xFFFFFFFF, 0, 1}, {0x80000000, 0xFFFFFFFF, 0, 0x80000000}, {0x80000000, 0, 0x80000000, 1}, {305402420, 1450727032, 0x12341234, 0},
        {uint32_t(-7), 2, 0xFFFFFFFF, uint32_t(-3)},                     // not on record: the quotient is cut, the rest has the sign of the dividend
    };
    for (const Quotient& q : quotients) check_quotient(m, "div", q);
    CHECK_EQ(m.call("move_hi_lo", 0x80000001u, 0x7FFFFFFFu), 0x80000001u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x7FFFFFFFu);
}
template <class Machine> void check_division(Machine& m) {
    check_signed_division(m);
    const Quotient quotients[] = {
        {0, 0, 0, 0xFFFFFFFF}, {0, 1, 0, 0}, {53, 2, 1, 0x1A}, {0xFFFFFFFF, 1, 0, 0xFFFFFFFF}, {1, 0xFFFFFFFF, 1, 0}, {0xFFFFFFFF, 0, 0xFFFFFFFF, 0xFFFFFFFF}, {uint32_t(-53), 0, 0xFFFFFFCB, 0xFFFFFFFF},
        {0x80000000, 0xFFFFFFFF, 0x80000000, 0}, {0x80000000, 0, 0x80000000, 0xFFFFFFFF},
    };
    for (const Quotient& q : quotients) check_quotient(m, "divu", q);
}
template <class Machine> void check_multiplication(Machine& m) {
    const uint32_t numbers[] = {0, 1, 2, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0x12345678, 0xDEADBEEF};
    for (const uint32_t a : numbers) for (const uint32_t b : numbers) {
        const uint64_t s = uint64_t(int64_t(int32_t(a)) * int64_t(int32_t(b))), u = uint64_t(a) * b;
        check_quotient(m, "mult", {a, b, uint32_t(s >> 32), uint32_t(s)});
        check_quotient(m, "multu", {a, b, uint32_t(u >> 32), uint32_t(u)});
    }
}

// Against the bytes, one at a time: the definition of what an unaligned word is.
template <class Machine> void check_unaligned(Machine& m) {
    const bool big = Machine::Memory::big_endian;
    const uint32_t data = m.address_of_data(m.kData);
    const auto word_at = [&](uint32_t address) {
        uint32_t w = 0;
        for (uint32_t k = 0; k < 4; ++k) w |= uint32_t(m.template read<uint8_t>(address + k)) << 8 * (big ? 3 - k : k);
        return w;
    };
    for (uint32_t k = 0; k < 16; ++k) m.template write<uint8_t>(data + k, uint8_t(0x81 + 7 * k));
    for (uint32_t shift = 0; shift < 4; ++shift) {
        CHECK_EQ(m.call("load_unaligned", data + shift), word_at(data + shift));
        // Alone, each takes the bytes on its side of the address, up to the end of the aligned word.
        const uint32_t before = 0xAABBCCDD, word = word_at(data), left = 8 * (big ? shift : 3 - shift), right = 24 - left;
        CHECK_EQ(m.call("only_lwl", data + shift, before), (left ? before & ((1u << left) - 1) : 0u) | word << left);
        CHECK_EQ(m.call("only_lwr", data + shift, before), (right ? before & ~(0xFFFFFFFFu >> right) : 0u) | word >> right);
    }
    for (uint32_t shift = 0; shift < 4; ++shift) {
        for (uint32_t k = 0; k < 12; ++k) m.template write<uint8_t>(data + k, uint8_t(0xE0 + k));
        m.call("store_unaligned", data + shift, 0x12345678u);
        CHECK_EQ(word_at(data + shift), 0x12345678u);
        for (uint32_t k = 0; k < 12; ++k) if (k < shift || k >= shift + 4) CHECK_EQ(m.template read<uint8_t>(data + k), uint8_t(0xE0 + k));
    }
}

template <class Machine> void check_calls_to_the_host(Machine& m) {
    m.at_syscall = [](auto& ctx) { set32(ctx.r[2], 0x77); };
    CHECK_EQ(m.call("ask"), 0x77u);
    CHECK_EQ(m.syscalls.size(), size_t(1));
    CHECK_EQ(m.syscalls[0].pc, m["ask"]);
    CHECK_EQ(m.syscalls[0].code, 5u);
    CHECK_EQ(m.syscalls[0].next, m["ask"] + 4);
    CHECK_EQ(m.breaks.size(), size_t(1));
    CHECK_EQ(m.breaks[0].pc, m["ask"] + 4);
    CHECK_EQ(m.breaks[0].code, 7u << 10);
    CHECK_EQ(m.breaks[0].next, m["ask"] + 8);
    // In the slot of a branch the host is told where the program goes on.
    CHECK_EQ(m.call("ask_in_slot", 1), 1u);
    CHECK_EQ(m.syscalls.back().pc, m["ask_in_slot"] + 4);
    CHECK_EQ(m.syscalls.back().next, m["ask_in_slot"] + 16);
    CHECK_EQ(m.call("ask_in_slot", 0), 0u);
    CHECK_EQ(m.syscalls.back().next, m["ask_in_slot"] + 8);
    CHECK_EQ(m.syscalls.size(), size_t(3));
    m.at_syscall = nullptr;

    CHECK_EQ(m.call("add_checked", 0x7FFFFFFF, 1), 123u);
    CHECK_EQ(m.call("add_checked", 0x80000000u, 0xFFFFFFFFu), 123u);
    CHECK_EQ(m.call("add_checked", 0x7FFFFFFF, -1), 0x7FFFFFFEu);
    CHECK_EQ(m.call("addi_checked", 0x7FFFFFF0), 123u);
    CHECK_EQ(m.call("addi_checked", -100), 0u);
    CHECK_EQ(m.call("sub_checked", 0x80000000u, 1), 123u);
    CHECK_EQ(m.call("sub_checked", 5, 7), 0xFFFFFFFEu);
    CHECK_EQ(m.overflows.size(), size_t(4));
    CHECK_EQ(m.overflows[0].pc, m["add_checked"] + 4);
    CHECK_EQ(m.overflows[0].next, m["add_checked"] + 8);
    m.syscalls.clear();
    m.breaks.clear();
    m.overflows.clear();
}

template <class Machine> void check_linked(Machine& m) {
    const uint32_t counter = m.address_of_data(m.kData);
    m.template write<uint32_t>(counter, 7);
    CHECK_EQ(m.call("increment", counter), 1u);
    CHECK_EQ(m.template read<uint32_t>(counter), 8u);
    CHECK_EQ(m.call("increment_interrupted", counter), 1u);
    CHECK_EQ(m.template read<uint32_t>(counter), 9u);
    m.at_syscall = [](auto& ctx) { ctx.ll_bit = 0; };                    // another thread ran
    CHECK_EQ(m.call("increment_interrupted", counter), 0u);
    CHECK_EQ(m.template read<uint32_t>(counter), 9u);
    m.at_syscall = nullptr;
}

// Every trap over pairs of numbers of the processor's width (uint32_t or uint64_t): the host hears of exactly the ones whose condition holds, and the program goes on after them.
template <class U, class S, class Machine> void check_traps(Machine& m) {
    const U numbers[] = {0, 1, U(S(-5)), U(S(-6)), U(S(-1)), U(~U(0) >> 1), U(U(1) << (8 * sizeof(U) - 1)), 100};
    const U five = U(S(-5));
    const auto check = [&m](const char* name, U a, U b, bool expected) {
        m.traps.clear();
        CHECK_EQ(m.call(name, a, b), 1u);
        CHECK_EQ(m.traps.size(), size_t(expected ? 1 : 0));
        if (!m.traps.empty()) CHECK(m.traps[0].pc == m[name] && m.traps[0].next == m[name] + 4);
    };
    for (const U a : numbers) for (const U b : numbers) {
        check("trap_tge", a, b, S(a) >= S(b));
        check("trap_tgeu", a, b, a >= b);
        check("trap_tlt", a, b, S(a) < S(b));
        check("trap_tltu", a, b, a < b);
        check("trap_teq", a, b, a == b);
        check("trap_tne", a, b, a != b);
        check("trap_tgei", a, b, S(a) >= S(-5));
        check("trap_tgeiu", a, b, a >= five);
        check("trap_tlti", a, b, S(a) < S(-5));
        check("trap_tltiu", a, b, a < five);
        check("trap_teqi", a, b, a == five);
        check("trap_tnei", a, b, a != five);
    }
}

template <class Machine> void check_long_jump(Machine& m) {
    const uint32_t buffer = m.address_of_data(m.kData), stack = lo32(m.ctx.r[29]);
    set32(m.ctx.r[16], 0x1234);
    set32(m.ctx.r[17], 7);
    for (const int depth : {0, 1, 50}) {
        CHECK_EQ(m.call("guarded", buffer, depth), 47u);
        CHECK_EQ(lo32(m.ctx.r[16]), 0x1234u);                            // s0 as the caller left it
        CHECK_EQ(lo32(m.ctx.r[17]), 7u);                                 // no function that was left went on
        CHECK_EQ(lo32(m.ctx.r[29]), stack);
    }
    CHECK_EQ(m.call("home_in_disguise", 5), 6u);
    CHECK_EQ(m.call("apply", m["home_in_disguise"], 7, 0), 8u);          // from the guest and from the host
    CHECK_EQ(m.calls_to_nowhere, 0u);
}

}  // namespace nue::legacy::mips::test
