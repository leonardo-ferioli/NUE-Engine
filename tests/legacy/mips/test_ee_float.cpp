// The Emotion Engine's coprocessor 1 through the whole path: assembled (make_ee_float.cpp), translated by nue_mips_recomp, compiled, run, and compared with what a PlayStation 2 answered (ee_float_records.hpp: 901
// lines of ps2autotests, ISC; its flags and control registers). Then what the records do not ask: results over an operand, the flags of every operation, the accumulator, and functions as programs have them.
#include "ee_float.h"

#include "ee_float_operations.hpp"
#include "ee_float_records.hpp"
#include "ee_float_reference.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;
namespace reference = ee_float_reference;

struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };
using Machine = PipelineMachine<EeEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_ee_float "/ee_float.nmp";
static const std::string kRecords = NUE_EE_FLOAT_RECORDS "/ee_float_";
static constexpr uint32_t kGarbage = 0x00001337;

static uint32_t bits(float v) { uint32_t b; std::memcpy(&b, &v, 4); return b; }
static void expect(uint32_t got, uint32_t wanted, const std::string& what) {
    if (got != wanted) std::printf("  %s: %08x instead of %08x\n", what.c_str(), unsigned(got), unsigned(wanted));
    CHECK(got == wanted);
}

// The registers that an operation can see or change
struct Values { uint32_t d = kGarbage, x = 0, y = 0, acc = 0, fcr31 = 0; bool acc_over = false; };
static Values run(Machine& m, const std::string& function, const Values& v) {
    m.ctx.f[0].u32 = v.d;
    m.ctx.f[1].u32 = v.x;
    m.ctx.f[2].u32 = v.y;
    m.ctx.f[3].u32 = 0xDEADBEEF;
    m.ctx.acc.u32 = v.acc;
    m.ctx.acc_over = v.acc_over;
    m.ctx.fcr31 = v.fcr31;
    call_guest<EeEnv>(m.ctx, m.base(), m[function.c_str()]);
    CHECK_EQ(m.ctx.f[3].u32, 0xDEADBEEFu);
    return {m.ctx.f[0].u32, m.ctx.f[1].u32, m.ctx.f[2].u32, m.ctx.acc.u32, m.ctx.fcr31, m.ctx.acc_over != 0};
}
static const FloatOperation* operation(const std::string& name) {
    for (const FloatOperation& o : kFloatOperations) if (name == o.name) return &o;
    return nullptr;
}

// The other functions of an operation have to say the same as `op $f0, $f1, $f2`.
static void check_other_registers(Machine& m, const FloatOperation& o, const Values& before, const Values& after) {
    const std::string name = o.name;
    if (o.form == FloatForm::acc || o.form == FloatForm::compare) return;
    if (o.form != FloatForm::root) {
        const Values v = run(m, name + "_to_first", before);
        expect(v.x, after.d, name + " over its first operand");
        expect(v.fcr31, after.fcr31, name + " over its first operand, fcr31");
        CHECK_EQ(v.d, before.d);
        CHECK_EQ(v.y, before.y);
    }
    if (o.form != FloatForm::one) {
        const Values v = run(m, name + "_to_second", before);
        expect(v.y, after.d, name + " over its second operand");
        CHECK_EQ(v.d, before.d);
        CHECK_EQ(v.x, before.x);
    }
}

TEST_CASE(what_a_console_answered) {
    Machine m(kGuest, eef_module);
    std::set<std::string> seen;
    for (const FloatFile& file : kFloatFiles) {
        const std::vector<FloatRecord> records = read_float_records(kRecords + file.name);
        CHECK_EQ(records.size(), file.lines);
        for (const FloatRecord& r : records) {
            const FloatOperation* o = operation(r.operation);
            if (!o) { std::printf("  no operation for: %s\n", r.text.c_str()); CHECK(false); continue; }
            seen.insert(r.operation);
            Values v;
            v.x = r.operands[0];
            v.y = r.operands.back();
            if (r.has_acc) {
                // The console's program gave the accumulator its number by adding -0 to it.
                Values given;
                given.x = r.acc;
                given.y = 0x80000000;
                const Values set = run(m, "adda_s", given);
                v.acc = set.acc;
                v.acc_over = set.acc_over;
                CHECK(!set.acc_over);
            }
            const Values after = run(m, r.operation, v);
            expect(after.x, v.x, r.text + " changes its first operand");
            expect(after.y, v.y, r.text + " changes its second operand");
            switch (o->form) {
            case FloatForm::acc: expect(after.acc, r.result, r.text); CHECK_EQ(after.d, v.d); break;
            case FloatForm::compare: expect(after.fcr31, r.result ? 0x00800000u : 0u, r.text); CHECK_EQ(after.d, v.d); break;
            default: expect(after.d, r.result, r.text); expect(after.acc, r.has_acc_after ? r.acc_after : v.acc, r.text + " (accumulator)"); break;
            }
            check_other_registers(m, *o, v, after);
        }
    }
    for (const FloatOperation& o : kFloatOperations) {
        if (!seen.count(o.name)) std::printf("  no record of %s\n", o.name);
        CHECK(seen.count(o.name) == 1);
    }
}

// ee_float_fcr.expected, the lines from "Flag situations:" on: a name, then what cfc1 reads
TEST_CASE(flags_that_a_console_showed) {
    Machine m(kGuest, eef_module);
    const struct { const char* name; const char* function; } situations[] = {
        {"sqrt(-1):", "root_of_minus_one"}, {"Divide zero by zero:", "zero_by_zero"}, {"Divide one by zero:", "one_by_zero"}, {"NAN math:", "not_a_number"},
        {"Overflow:", "overflow"}, {"Underflow:", "underflow_by_div"}, {"Inexact:", "inexact"},
    };
    const struct { const char* name; uint32_t value; } written[] = {
        {"Update rounding mode (RM):", 0x00000003}, {"Update flags:", 0x0000007C}, {"Update enables:", 0x00000F80}, {"Update cause:", 0x0001F000}, {"Update unimplemented (E):", 0x00020000},
        {"Update flushing (FS):", 0x01000000}, {"Update flushing (FO):", 0x00400000}, {"Update flushing (FN):", 0x00200000}, {"Update FCC:", 0x00800000}, {"Update FCC1-7:", 0xFE000000}, {"Update unknown:", 0x001C0000},
    };
    const std::vector<std::string> lines = recorded_lines(kRecords + "fcr.expected");
    unsigned found = 0;
    for (size_t k = 0; k + 1 < lines.size(); ++k) {
        const size_t at = lines[k + 1].find("fcr31: ");
        unsigned value = 0;
        if (at == std::string::npos || std::sscanf(lines[k + 1].c_str() + at, "fcr31: %8x", &value) != 1) continue;
        for (const auto& s : situations) if (lines[k] == s.name) { ++found; expect(m.call(s.function), value, s.name); }
        for (const auto& w : written) if (lines[k] == w.name) { ++found; expect(m.call("control", w.value), value, w.name); }
    }
    CHECK_EQ(found, 18u);
    // "Update fcr0: fcr0: 00002e30, fcr31: 01000001"; "fcr0: 00002e30, ... fcr15: 00002e30, fcr16: 01000001, ... fcr31: 01000001"; after "Update flags" all of the second half reads 01000079
    m.ctx.fcr31 = 0;
    CHECK_EQ(m.call("write_revision", 0xDEADBEEF), 0x2E30u);
    CHECK_EQ(m.ctx.fcr31, 0u);
    for (const uint32_t flags : {0u, 0x78u}) {
        m.ctx.fcr31 = flags;
        m.call("all_controls", Machine::kData);
        for (uint32_t n = 0; n < 32; ++n) CHECK_EQ(m.read<uint32_t>(Machine::kData + 4 * n), n < 16 ? 0x2E30u : 0x01000001u | flags);
    }
    // tests/cpu/ee_fpu/transfer.expected: "ctc1: ffffffff ffffffff 00000000 0183c079"
    CHECK_EQ(m.call("control", 0xFFFFFFFF), 0x0183C079u);
}

// The bits of fcr31 after an operation that says these things: causes 17 to 14 and the ones that stay, 6 to 3, for invalid, by zero, over, under
static uint32_t flags_after(uint32_t before, const reference::Outcome& r, bool divides) {
    if (divides) return (before & ~0x30000u) | (r.invalid ? 0x20040u : 0u) | (r.by_zero ? 0x10020u : 0u);
    return (before & ~0xC000u) | (r.over ? 0x8010u : 0u) | (r.under ? 0x4008u : 0u) | (r.lost ? 0x8u : 0u);
}

// Every operation over operands of every kind, with the flags, against the rules written another way
TEST_CASE(every_operation) {
    Machine m(kGuest, eef_module);
    reference::Random random;
    unsigned looked = 0;
    for (const FloatOperation& o : kFloatOperations) {
        const std::string name = o.name;
        for (unsigned k = 0; k < 1500; ++k) {
            Values v;
            v.d = random.next();
            v.x = random.operand();
            v.y = random.beside(v.x);
            v.fcr31 = random.next() & 0x0083C078;
            v.acc_over = random.next() % 8 == 0;
            v.acc = v.acc_over ? 0x7FFFFFFF | (random.next() & 0x80000000) : k % 2 ? random.operand() : random.beside(reference::mul(v.x, v.y).bits);
            reference::Outcome r;
            uint32_t fcr31 = v.fcr31;
            bool divides = false, quiet = false;                     // quiet: says nothing about the flags at all
            if (name == "add_s" || name == "adda_s") r = reference::add(v.x, v.y);
            else if (name == "sub_s" || name == "suba_s") r = reference::sub(v.x, v.y);
            else if (name == "mul_s" || name == "mula_s") r = reference::mul(v.x, v.y);
            else if (name == "madd_s" || name == "madda_s") r = reference::madd(v.acc, v.acc_over, v.x, v.y, false);
            else if (name == "msub_s" || name == "msuba_s") r = reference::madd(v.acc, v.acc_over, v.x, v.y, true);
            else if (name == "div_s") { r = reference::div(v.x, v.y); divides = true; }
            else if (name == "sqrt_s") { r = reference::root(v.y); divides = true; }
            else if (name == "rsqrt_s") { r = reference::rsqrt(v.x, v.y); divides = true; }
            else if (name == "max_s") r.bits = reference::maximum(v.x, v.y);
            else if (name == "min_s") r.bits = reference::minimum(v.x, v.y);
            else if (name == "abs_s") r.bits = v.x & 0x7FFFFFFF;
            else if (name == "neg_s") r.bits = v.x ^ 0x80000000;
            else quiet = true;
            if (name == "mov_s") r.bits = v.x;
            if (name == "cvt_w_s") r.bits = reference::to_int(v.x, 0);
            if (name == "cvt_s_w") r.bits = reference::from_int(v.x, 0);
            if (o.form == FloatForm::compare) {
                const double x = reference::value(v.x), y = reference::value(v.y);
                const bool holds = name == "c_eq_s" ? x == y : name == "c_lt_s" ? x < y : name == "c_le_s" && x <= y;
                fcr31 = holds ? fcr31 | 0x00800000 : fcr31 & ~0x00800000u;
            }
            if (!quiet) fcr31 = flags_after(fcr31, r, divides);
            const Values after = run(m, name, v);
            char operands[96];
            std::snprintf(operands, sizeof operands, " %08x %08x, accumulator %08x%s, fcr31 %08x", unsigned(v.x), unsigned(v.y), unsigned(v.acc), v.acc_over ? " (over)" : "", unsigned(v.fcr31));
            const int failures = nue_test::failures();
            const bool to_acc = o.form == FloatForm::acc, has_result = !to_acc && o.form != FloatForm::compare;
            expect(after.d, has_result ? r.bits : v.d, name + operands);
            expect(after.acc, to_acc ? r.bits : v.acc, name + operands + ": accumulator");
            CHECK_EQ(after.acc_over, to_acc ? r.over : v.acc_over);
            expect(after.fcr31, fcr31, name + operands + ": fcr31");
            if (k % 8 == 0) check_other_registers(m, o, v, after);
            if (nue_test::failures() != failures) break;             // one wrong pair of an operation is enough to see
            ++looked;
        }
    }
    CHECK_EQ(looked, 24u * 1500);
}

// tests/cpu/ee_fpu/transfer.expected
TEST_CASE(moves) {
    Machine m(kGuest, eef_module);
    const uint32_t at = Machine::kData + 0x100;
    const struct { const char* ending; uint32_t place; } places[] = {{"_0", at}, {"_4", at + 4}, {"_minus_4", at - 4}};
    for (uint32_t k = 0; k < 4; ++k) m.write<uint32_t>(at - 4 + 4 * k, 0x7F800001 + k);                       // what a host would take for a NaN and change
    for (const auto& p : places) {
        m.ctx.f[0].u32 = 0;
        m.call((std::string("lwc1") + p.ending).c_str(), at);
        CHECK_EQ(m.ctx.f[0].u32, m.read<uint32_t>(p.place));
    }
    m.ctx.f[1].u32 = 0xFFBFFFFF;
    for (const auto& p : places) {
        m.call((std::string("swc1") + p.ending).c_str(), at);
        CHECK_EQ(m.read<uint32_t>(p.place), 0xFFBFFFFFu);
    }
    CHECK_EQ(m.read<uint32_t>(at + 8), 0x7F800004u);
    // "mfc1 negative: 80f0000f 80f0000f ffffffff bf800000", "mfc1 positive: 00f0000f 00f0000f 00000000 3f800000": the sign goes into the upper word, the upper half stays
    for (const uint32_t v : {0xBF800000u, 0x3F800000u}) {
        m.ctx.r[2] = Reg128{{1, 0x80F0000F80F0000Full}};
        m.ctx.f[1].u32 = v;
        call_guest<EeEnv>(m.ctx, m.base(), m["mfc1"]);
        CHECK(m.ctx.r[2].u64[0] == uint64_t(int64_t(int32_t(v))));
        CHECK(m.ctx.r[2].u64[1] == 0x80F0000F80F0000Full);
    }
    m.call("mfc1_to_zero");
    CHECK(m.ctx.r[0].u64[0] == 0 && m.ctx.r[0].u64[1] == 0);
    m.call("mtc1", 0x80F0000F);                                      // "mtc1 negative: 80f0000f/-0.00": a small number stays as it is
    CHECK_EQ(m.ctx.f[0].u32, 0x80F0000Fu);
    m.call("mtc1_zero");
    CHECK_EQ(m.ctx.f[0].u32, 0u);
}

// tests/cpu/ee_fpu/branch.expected: "bc1fl 1: skipped, ignored ra, skipped delay slot" and the others
TEST_CASE(branches) {
    Machine m(kGuest, eef_module);
    const auto look = [&](const char* name, float x, float y, uint32_t before) {
        m.ctx.f[1].u32 = bits(x);
        m.ctx.f[2].u32 = bits(y);
        return m.call(name, before);
    };
    for (const uint32_t before : {0u, 1u}) {
        CHECK_EQ(look("bc1f", 1, 2, before), 100u);
        CHECK_EQ(look("bc1f", 2, 1, before), 101u);
        CHECK_EQ(look("bc1t", 1, 2, before), 101u);
        CHECK_EQ(look("bc1t", 2, 1, before), 100u);
        CHECK_EQ(look("bc1fl", 1, 2, before), 0u);
        CHECK_EQ(look("bc1fl", 2, 1, before), 101u);
        CHECK_EQ(look("bc1tl", 1, 2, before), 101u);
        CHECK_EQ(look("bc1tl", 2, 1, before), 0u);
    }
}

TEST_CASE(functions) {
    Machine m(kGuest, eef_module);
    const uint32_t x = Machine::kData, y = Machine::kData + 0x400;
    reference::Random random;
    for (unsigned round = 0; round < 40; ++round) {
        const uint32_t n = 2 + round;
        uint32_t sum = 0;
        for (uint32_t k = 0; k < n; ++k) {
            const uint32_t a = 0x3E000000 + (random.next() & 0x83FFFFFF), b = 0x3E000000 + (random.next() & 0x83FFFFFF);
            m.write<uint32_t>(x + 4 * k, a);
            m.write<uint32_t>(y + 4 * k, b);
            sum = reference::madd(sum, false, a, b, false).bits;
        }
        m.call("dot", x, y, n);
        expect(m.ctx.f[0].u32, sum, "dot");

        uint32_t v[3], squares = 0;
        for (uint32_t k = 0; k < 3; ++k) {
            v[k] = 0x40000000 + (random.next() & 0x81FFFFFF);
            m.write<uint32_t>(x + 4 * k, v[k]);
            squares = k ? reference::madd(squares, false, v[k], v[k], false).bits : reference::mul(v[k], v[k]).bits;
        }
        const uint32_t length = reference::root(squares).bits;
        m.call("unit", x);
        expect(m.ctx.f[0].u32, length, "unit");
        for (uint32_t k = 0; k < 3; ++k) expect(m.read<uint32_t>(x + 4 * k), reference::div(v[k], length).bits, "unit, one of the three");
    }
    const auto clamped = [&](float value) {
        m.ctx.f[1].u32 = bits(value);
        m.ctx.f[2].u32 = bits(-128.0f);
        m.ctx.f[3].u32 = bits(127.0f);
        return int32_t(m.call("clamped"));
    };
    CHECK_EQ(clamped(3.99f), 3);
    CHECK_EQ(clamped(-3.99f), -3);
    CHECK_EQ(clamped(1000.0f), 127);
    CHECK_EQ(clamped(-1e30f), -128);
}

TEST_MAIN_BEGIN
RUN(what_a_console_answered);
RUN(flags_that_a_console_showed);
RUN(every_operation);
RUN(moves);
RUN(branches);
RUN(functions);
TEST_MAIN_END
