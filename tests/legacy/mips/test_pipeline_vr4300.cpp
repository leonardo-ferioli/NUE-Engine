// The Nintendo 64's processor: big-endian memory, 64-bit registers. The results of whole-number instructions are worked out here from their definition (MIPS III), and where the chip differs from the manual from ares
// (ares/n64/cpu/interpreter-ipu.cpp, commit 620acad1): each such line says so.
#include "pipeline_vr4300.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; static constexpr Abi abi = Abi::o32; };
using Machine = PipelineMachine<N64Env>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_vr4300 "/pipeline_vr4300.nmp";
static constexpr uint32_t kOperands = Machine::kData;

static uint64_t extend(uint32_t v) { return uint64_t(int64_t(int32_t(v))); }
static uint64_t operation(Machine& m, const char* name, uint64_t a, uint64_t b = 0) {
    m.write<uint64_t>(kOperands, a);
    m.write<uint64_t>(kOperands + 8, b);
    m.write<uint64_t>(kOperands + 16, 0xDEAD);
    m.call(name, kOperands);
    return m.read<uint64_t>(kOperands + 16);
}

static const uint64_t kNumbers[] = {0, 1, 2, 31, 33, 63, 64, 0xFFFFFFFFFFFFFFFFull, 0x7FFFFFFF, 0xFFFFFFFF80000000ull, 0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, 0x0123456789ABCDEFull, 0xFEDCBA9876543210ull,
                                    0x00000000FFFFFFFFull, 0x0000000080000000ull, 0x1111111100000000ull};

TEST_CASE(shared_functions) {
    Machine m(kGuest, n64_module);
    check_basics(m);
    check_delay_slots(m);
    check_unaligned(m);
    check_calls_to_the_host(m);
}

TEST_CASE(two_operands) {
    Machine m(kGuest, n64_module);
    for (const uint64_t a : kNumbers) for (const uint64_t b : kNumbers) {
        const uint32_t la = uint32_t(a), lb = uint32_t(b);
        // 32-bit results are sign extended; what is not arithmetic works on 64 bits
        CHECK(operation(m, "op_addu", a, b) == extend(la + lb));
        CHECK(operation(m, "op_subu", a, b) == extend(la - lb));
        CHECK(operation(m, "op_and", a, b) == (a & b));
        CHECK(operation(m, "op_or", a, b) == (a | b));
        CHECK(operation(m, "op_xor", a, b) == (a ^ b));
        CHECK(operation(m, "op_nor", a, b) == ~(a | b));
        CHECK(operation(m, "op_slt", a, b) == (int64_t(a) < int64_t(b) ? 1u : 0u));
        CHECK(operation(m, "op_sltu", a, b) == (a < b ? 1u : 0u));
        CHECK(operation(m, "op_daddu", a, b) == a + b);
        CHECK(operation(m, "op_dsubu", a, b) == a - b);
        CHECK(operation(m, "op_sllv", a, b) == extend(la << (b & 31)));
        CHECK(operation(m, "op_srlv", a, b) == extend(la >> (b & 31)));
        CHECK(operation(m, "op_srav", a, b) == extend(uint32_t(int64_t(a) >> (b & 31))));        // the chip shifts all 64 bits
        CHECK(operation(m, "op_dsllv", a, b) == a << (b & 63));
        CHECK(operation(m, "op_dsrlv", a, b) == a >> (b & 63));
        CHECK(operation(m, "op_dsrav", a, b) == uint64_t(int64_t(a) >> (b & 63)));
    }
}

TEST_CASE(one_operand) {
    Machine m(kGuest, n64_module);
    for (const uint64_t a : kNumbers) {
        const uint32_t low = uint32_t(a);
        CHECK(operation(m, "op_sll_5", a) == extend(low << 5));
        CHECK(operation(m, "op_srl_5", a) == extend(low >> 5));
        CHECK(operation(m, "op_sra_5", a) == extend(uint32_t(int64_t(a) >> 5)));
        CHECK(operation(m, "op_dsll_5", a) == a << 5);
        CHECK(operation(m, "op_dsrl_5", a) == a >> 5);
        CHECK(operation(m, "op_dsra_5", a) == uint64_t(int64_t(a) >> 5));
        CHECK(operation(m, "op_dsll32_5", a) == a << 37);
        CHECK(operation(m, "op_dsrl32_5", a) == a >> 37);
        CHECK(operation(m, "op_dsra32_5", a) == uint64_t(int64_t(a) >> 37));
        CHECK(operation(m, "op_addiu", a) == extend(low - 5));
        CHECK(operation(m, "op_daddiu", a) == a - 5);
        CHECK(operation(m, "op_slti", a) == (int64_t(a) < -5 ? 1u : 0u));
        CHECK(operation(m, "op_sltiu", a) == (a < uint64_t(int64_t(-5)) ? 1u : 0u));             // the number is sign extended, then taken without a sign
        CHECK(operation(m, "op_andi", a) == (a & 0xF0F0));
        CHECK(operation(m, "op_ori", a) == (a | 0xF0F0));
        CHECK(operation(m, "op_xori", a) == (a ^ 0xF0F0));
    }
    CHECK(operation(m, "op_lui", 0) == 0xFFFFFFFF80000000ull);
}

static void check_pair(Machine& m, const char* name, uint64_t a, uint64_t b, uint64_t hi, uint64_t lo) {
    CHECK(operation(m, name, a, b) == lo);
    CHECK(m.read<uint64_t>(kOperands + 24) == hi);
}

TEST_CASE(multiplication_and_division) {
    Machine m(kGuest, n64_module);
    const uint64_t minus = ~uint64_t(0), least = uint64_t(1) << 63;
    // 32 bits, with operands as compilers keep them
    check_pair(m, "op_mult", extend(0x80000000), extend(0x80000000), 0x40000000, 0);
    check_pair(m, "op_mult", extend(uint32_t(-3)), 5, minus, extend(uint32_t(-15)));
    check_pair(m, "op_multu", extend(0xFFFFFFFF), extend(0xFFFFFFFF), extend(0xFFFFFFFE), 1);
    check_pair(m, "op_div", extend(uint32_t(-7)), 2, extend(uint32_t(-1)), extend(uint32_t(-3)));
    check_pair(m, "op_div", extend(0x80000000), minus, 0, extend(0x80000000));
    check_pair(m, "op_div", 5, 0, 5, minus);
    check_pair(m, "op_div", extend(uint32_t(-5)), 0, extend(uint32_t(-5)), 1);
    check_pair(m, "op_divu", extend(0xFFFFFFFE), 16, 14, 0x0FFFFFFF);
    check_pair(m, "op_divu", extend(0x80000000), 0, extend(0x80000000), minus);
    // and with others: the chip multiplies 64 bits by 35, and divides by all 64
    check_pair(m, "op_mult", 0x0000000100000000ull, 3, 3, 0);
    check_pair(m, "op_mult", 2, 0x0000000400000001ull, extend(0xFFFFFFF8), 2);
    check_pair(m, "op_div", 100, 0x0000000100000000ull, 100, 0);
    // 64 bits
    check_pair(m, "op_dmultu", minus, minus, minus - 1, 1);
    check_pair(m, "op_dmultu", 0x0123456789ABCDEFull, 0xFEDCBA9876543210ull, 0x0121FA00AD77D742ull, 0x2236D88FE5618CF0ull);
    check_pair(m, "op_dmult", minus, minus, 0, 1);
    check_pair(m, "op_dmult", least, 2, minus, 0);
    check_pair(m, "op_dmult", uint64_t(-3), 5, minus, uint64_t(-15));
    check_pair(m, "op_ddiv", uint64_t(-7), 2, minus, uint64_t(-3));
    check_pair(m, "op_ddiv", least, minus, 0, least);
    check_pair(m, "op_ddiv", 9, 0, 9, minus);
    check_pair(m, "op_ddiv", uint64_t(-9), 0, uint64_t(-9), 1);
    check_pair(m, "op_ddivu", minus, 10, 5, 0x1999999999999999ull);
    check_pair(m, "op_ddivu", minus, 0, minus, minus);
}

TEST_CASE(overflow_in_64_bits) {
    Machine m(kGuest, n64_module);
    const uint64_t most = 0x7FFFFFFFFFFFFFFFull, least = most + 1;
    CHECK(operation(m, "op_dadd", most, 1) == 5);
    CHECK(operation(m, "op_dadd", 0x7FFFFFFF, 1) == 0x80000000ull);
    CHECK(operation(m, "op_dadd", least, ~uint64_t(0)) == 5);
    CHECK(operation(m, "op_dsub", least, 1) == 5);
    CHECK(operation(m, "op_dsub", 1, 2) == ~uint64_t(0));
    CHECK(operation(m, "op_daddi", most) == 5);
    CHECK(operation(m, "op_daddi", 41) == 42);
    CHECK_EQ(m.overflows.size(), size_t(4));
}

TEST_CASE(big_endian_memory) {
    Machine m(kGuest, n64_module);
    const uint32_t from = Machine::kData, to = from + 0x40;
    for (uint32_t k = 0; k < 16; ++k) m.write<uint8_t>(from + k, uint8_t(0x91 + k));
    CHECK_EQ(m.read<uint32_t>(from), 0x91929394u);                       // the first byte is the most significant one
    m.call("load_word", from, to);
    CHECK(m.read<uint64_t>(to) == 0xFFFFFFFF91929394ull);
    CHECK(m.read<uint64_t>(to + 8) == 0x0000000091929394ull);
    for (uint32_t a = 0; a < 8; ++a) for (uint32_t b = 0; b < 8; ++b) {
        for (uint32_t k = 0; k < 24; ++k) m.write<uint8_t>(to + k, 0x11);
        m.call("copy_unaligned", from + a, to + b);
        CHECK(!std::memcmp(m.base() + to + b, m.base() + from + a, 8));
        for (uint32_t k = 0; k < 24; ++k) if (k < b || k >= b + 8) CHECK_EQ(m.read<uint8_t>(to + k), uint8_t(0x11));
    }
    // ares: lwr that does not reach the first byte of the word leaves the upper half of the register alone; when it does, the register is the sign extension
    m.write<uint64_t>(to, 0x1234567800000000ull);
    m.call("lwr_keeps_upper", from + 1, to);
    CHECK(m.read<uint64_t>(to + 8) == 0x1234567800009192ull);
    m.call("lwr_keeps_upper", from + 3, to);
    CHECK(m.read<uint64_t>(to + 8) == 0xFFFFFFFF91929394ull);
}

TEST_CASE(load_linked) {
    Machine m(kGuest, n64_module);
    check_linked(m);
    m.write<uint64_t>(Machine::kData, 0x00000001FFFFFFFFull);
    CHECK_EQ(m.call("increment_doubleword", Machine::kData), 1u);
    CHECK(m.read<uint64_t>(Machine::kData) == 0x0000000200000000ull);
}

// Operands of 64 bits do not fit the calling convention's registers: they are put there by hand.
struct WideMachine {
    Machine m{kGuest, n64_module};
    std::vector<Machine::Event>& traps = m.traps;
    uint32_t operator[](const char* name) const { return m[name]; }
    uint32_t call(const char* name, uint64_t a, uint64_t b) {
        set64(m.ctx.r[4], a);
        set64(m.ctx.r[5], b);
        return call_guest<N64Env, uint32_t>(m.ctx, m.base(), m[name]);
    }
};
TEST_CASE(traps) { WideMachine m; check_traps<uint64_t, int64_t>(m); }

TEST_CASE(linking_branches) {
    Machine m(kGuest, n64_module);
    CHECK_EQ(m.call("call_if_positive", 1), 42u);
    CHECK_EQ(lo32(m.ctx.r[3]), 7u);
    CHECK_EQ(m.call("call_if_positive", -1), m["call_if_positive"] + 20);
    CHECK_EQ(lo32(m.ctx.r[3]), 7u);
    CHECK_EQ(m.call("call_if_positive_likely", 0), 42u);
    CHECK_EQ(lo32(m.ctx.r[3]), 7u);
    CHECK_EQ(m.call("call_if_positive_likely", -1), m["call_if_positive_likely"] + 20);
    CHECK_EQ(lo32(m.ctx.r[3]), 0u);
}

TEST_CASE(likely_branches) {
    Machine m(kGuest, n64_module);
    const auto taken = [&m](const char* name, uint64_t a, uint64_t b, bool expected, bool always_runs_its_slot = false) {
        m.write<uint64_t>(kOperands, a);
        m.write<uint64_t>(kOperands + 8, b);
        CHECK_EQ(m.call(name, kOperands), expected ? 1u : 0u);
        CHECK_EQ(lo32(m.ctx.r[3]), expected || always_runs_its_slot ? 7u : 0u);
    };
    const uint64_t high = 0x100000000ull, minus = ~uint64_t(0);
    taken("likely_beq", 5, 5, true);
    taken("likely_beq", 5, 5 + high, false);                             // all 64 bits are compared
    taken("likely_bne", 5, 5, false);
    taken("likely_bne", 5, 5 + high, true);
    taken("likely_blez", 0, 0, true);
    taken("likely_blez", high, 0, false);
    taken("likely_blez", minus, 0, true);
    taken("likely_bgtz", high, 0, true);
    taken("likely_bgtz", 0, 0, false);
    taken("likely_bltz", minus, 0, true);
    taken("likely_bltz", 0x80000000, 0, false);                          // bit 63 is the sign
    taken("likely_bgez", 0x80000000, 0, true);
    taken("likely_bgez", minus, 0, false);
    taken("plain_beq", 1, 2, false, true);
    taken("plain_beq", 2, 2, true, true);
    taken("plain_bltz", 1, 0, false, true);

    for (uint32_t k = 0; k < 5; ++k) m.write<uint32_t>(kOperands + 4 * k, 9);
    m.write<uint32_t>(kOperands + 20, 0);
    set32(m.ctx.r[3], 0);
    CHECK_EQ(m.call("count_words", kOperands), 5u);
    CHECK_EQ(lo32(m.ctx.r[3]), 4u);                                      // the slot ran on the four ways back
}

TEST_CASE(traps_and_coprocessor_0) {
    Machine m(kGuest, n64_module);
    CHECK_EQ(m.call("guarded_division", 700, 9), 77u);
    CHECK(m.traps.empty());
    m.call("guarded_division", 700, 0);                                  // teq; the quotient by zero is -1, less than 100; 700 is not less than 0
    CHECK_EQ(m.traps.size(), size_t(1));
    CHECK_EQ(m.traps[0].pc, m["guarded_division"] + 4);
    m.call("guarded_division", 700, 1);
    CHECK_EQ(m.traps.size(), size_t(2));
    CHECK_EQ(m.traps[1].pc, m["guarded_division"] + 12);
    m.call("guarded_division", 1, 2);
    CHECK_EQ(m.traps.size(), size_t(3));
    CHECK_EQ(m.traps[2].next, m["guarded_division"] + 20);

    m.write<uint64_t>(kOperands, 0x0123456789ABCDEFull);
    CHECK_EQ(m.call("coprocessor", kOperands), 88u);                     // the host leaves ctx.pc where it is after eret: the next function
    CHECK_EQ(m.cop0_writes.size(), size_t(2));
    CHECK(m.cop0_writes[0].reg == 30 && m.cop0_writes[0].value == 0x0123456789ABCDEFull);
    CHECK(m.cop0_writes[1].reg == 14 && m.cop0_writes[1].value == 0xFFFFFFFF89ABCDEFull);
    CHECK(m.read<uint64_t>(kOperands + 8) == 0x0123456789ABCDEFull);
    CHECK_EQ(m.coprocessor.size(), size_t(2));
    CHECK_EQ(m.coprocessor[0].code, 0x42000008u);
    CHECK_EQ(m.coprocessor[1].code, 0x42000018u);
}

TEST_CASE(overlays) {
    Machine m(kGuest, n64_module);
    m.load(m.section("ovl_b"), 0x40000);
    CHECK_EQ(m.call("in_overlay", 1), 201u);
    m.load(m.section("ovl_a"), 0x40000);
    CHECK_EQ(m.call("in_overlay", 1), 101u);
    CHECK(m.section("ovl_a").key == 0x1000 && !m.section("ovl_a").resumable);
    CHECK(m.section("ovl_a").hash == code_hash(m.base() + 0x40000, m.section("ovl_a").size));
}

static int32_t replacement(int32_t a) { return a * 100; }
TEST_CASE(a_function_that_the_host_replaces) {
    Machine::resolve = [](const ImportStub& i) -> Function<Vr4300Context>* { return !std::strcmp(i.library, "libultra") && !std::strcmp(i.name, "osReplaced") ? &guest_function<N64Env, &replacement> : nullptr; };
    Machine m(kGuest, n64_module);
    CHECK_EQ(n64_module.import_count, 1u);
    CHECK_EQ(m.call<int32_t>("calls_replaced", 4), 1000);
    CHECK(m.untranslated.empty());
}

TEST_MAIN_BEGIN
RUN(shared_functions);
RUN(two_operands);
RUN(one_operand);
RUN(multiplication_and_division);
RUN(overflow_in_64_bits);
RUN(big_endian_memory);
RUN(load_linked);
RUN(traps);
RUN(linking_branches);
RUN(likely_branches);
RUN(traps_and_coprocessor_0);
RUN(overlays);
RUN(a_function_that_the_host_replaces);
TEST_MAIN_END
