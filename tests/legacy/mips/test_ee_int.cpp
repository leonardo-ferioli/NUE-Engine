// The whole-number instructions that only the Emotion Engine has, through the whole path: assembled (make_ee_int.cpp), translated by nue_mips_recomp, compiled, run, and compared with what a PlayStation 2 answered
// (ee_int_records.hpp: 2885 lines of ps2autotests, ISC). Then what the records do not ask: results that go over an operand, to $0 or come from $0, every amount of a shift, and 128-bit memory.
#include "ee_int.h"

#include "ee_int_operations.hpp"
#include "ee_int_records.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };
using Machine = PipelineMachine<EeEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_ee_int "/ee_int.nmp";
static const std::string kRecords = NUE_EE_INT_RECORDS "/ee_int_";

static bool same(const Reg128& a, const Reg128& b) { return a.u64[0] == b.u64[0] && a.u64[1] == b.u64[1]; }
static std::string text(const Reg128& r) {
    char s[40];
    std::snprintf(s, sizeof s, "%08x %08x %08x %08x", r.u32[3], r.u32[2], r.u32[1], r.u32[0]);
    return s;
}
// One check, with the values when it fails
static void expect(const Reg128& got, const Reg128& wanted, const std::string& what) {
    if (!same(got, wanted)) std::printf("  %s: %s instead of %s\n", what.c_str(), text(got).c_str(), text(wanted).c_str());
    CHECK(same(got, wanted));
}

// The registers that an operation can see or change. d is v0, x is a0, y is a1.
struct Values { Reg128 d = {}, x = {}, y = {}, hi = {}, lo = {}; };
static Values run(Machine& m, const std::string& function, const Values& v) {
    m.ctx.r[2] = v.d;
    m.ctx.r[4] = v.x;
    m.ctx.r[5] = v.y;
    m.ctx.hi = v.hi;
    m.ctx.lo = v.lo;
    call_guest<EeEnv>(m.ctx, m.base(), m[function.c_str()]);
    CHECK(same(m.ctx.r[0], Reg128{}));
    return {m.ctx.r[2], m.ctx.r[4], m.ctx.r[5], m.ctx.hi, m.ctx.lo};
}
static const Operation* operation(const std::string& name) {
    for (const Operation& o : kOperations) if (name == o.name) return &o;
    return nullptr;
}
// The result as it goes to a register that held `before`
static Reg128 placed(const Operation& o, const Reg128& result, const Reg128& before) { return Reg128{{result.u64[0], o.whole ? result.u64[1] : before.u64[1]}}; }

// The other functions of an operation have to say the same as `op v0, a0, a1`, whose answer is on record.
static void check_other_registers(Machine& m, const Operation& o, const std::string& function, const Values& before, const Values& after) {
    const std::string name = o.name;
    const bool result = o.form == Form::two || o.form == Form::one || o.form == Form::from || o.form == Form::amount, first = o.form != Form::from, second = o.form == Form::two;
    const auto pair = [&](const Values& v, const std::string& what) {
        expect(v.hi, after.hi, what + ", HI");
        expect(v.lo, after.lo, what + ", LO");
    };
    expect(after.x, before.x, function + " changes its first operand");
    expect(after.y, before.y, function + " changes its second operand");
    if (!result) { expect(after.d, before.d, function + " changes v0"); return; }
    if (first) {
        const Values v = run(m, name + "_to_first", before);
        expect(v.x, placed(o, after.d, before.x), name + " over its first operand");
        expect(v.d, before.d, name + "_to_first changes v0");
        pair(v, name + " over its first operand");
    }
    if (second) {
        const Values v = run(m, name + "_to_second", before);
        expect(v.y, placed(o, after.d, before.y), name + " over its second operand");
        pair(v, name + " over its second operand");
    }
    const Values v = run(m, name + "_to_zero", before);
    expect(v.d, before.d, name + "_to_zero changes v0");
    pair(v, name + " to $0");
}

static std::set<std::string> seen;                               // the operations that a record asked for

static void check_records(const char* file, bool both_halves, size_t lines) {
    Machine m(kGuest, eei_module);
    const std::vector<Record> records = read_records(kRecords + file, both_halves);
    CHECK_EQ(records.size(), lines);
    for (const Record& r : records) {
        const Operation* o = operation(r.operation);
        if (!o || r.operands.empty() || r.operands.size() > 2) { std::printf("  no operation for: %s\n", r.text.c_str()); CHECK(false); continue; }
        seen.insert(r.operation);
        Values v;
        v.x = r.operands[0];
        v.y = r.operands.back();
        v.hi = r.hi_before;
        v.lo = r.lo_before;
        // What the console's program had in rd: the operand itself where there is only one register, otherwise 0x1337
        v.d = o->form == Form::from ? v.x : r.constants ? kGarbage : words(0x1337, 0, both_halves ? 0x1337 : 0x1339, both_halves ? 0 : 0x133A);
        const std::string function = o->form == Form::amount ? r.operation + "_by_" + std::to_string(r.numbers.back()) : r.operation;
        const Values after = run(m, function, v);
        if (r.has_result) {
            const Reg128 got = o->form == Form::to ? after.x : after.d;
            Reg128 wanted = r.result;
            if (!both_halves && !r.constants) wanted.u64[1] = kGarbage.u64[1];                 // the console's program did not say what was there; it stays, whatever it is
            expect(got, wanted, r.text);
        }
        if (r.has_pair) {
            expect(after.hi, r.hi, r.text + " (HI1 HI)");
            expect(after.lo, r.lo, r.text + " (LO1 LO)");
        } else {
            expect(after.hi, v.hi, function + " changes HI");
            expect(after.lo, v.lo, function + " changes LO");
        }
        if (o->form == Form::amount && r.numbers.back() != 5) continue;                        // the other functions shift by 5
        check_other_registers(m, *o, function, v, after);
    }
}

TEST_CASE(recorded_arithmetic) { check_records("simd_arithmetic.expected", true, 667); }
TEST_CASE(recorded_comparisons) { check_records("simd_compare.expected", true, 162); }
TEST_CASE(recorded_logic_and_shifts) { check_records("simd_logic.expected", true, 356); }
TEST_CASE(recorded_shuffles) { check_records("simd_shuffle.expected", true, 558); }
TEST_CASE(recorded_parallel_multiplications) { check_records("simd_muldiv.expected", true, 702); }
TEST_CASE(recorded_multiplications) { check_records("muldiv.expected", false, 440); }
TEST_CASE(every_operation_has_a_record) {
    for (const Operation& o : kOperations) {
        if (!seen.count(o.name)) std::printf("  %s\n", o.name);
        CHECK(seen.count(o.name) == 1);
    }
}

// An operand register that is $0 gives what a register with 128 zeros gives.
TEST_CASE(zero_as_an_operand) {
    Machine m(kGuest, eei_module);
    Values v;
    v.d = kGarbage;
    v.x = words(0x80FF127F, 0xFF807F34, 0x567F80FF, 0x7F78FF80);
    v.y = words(0x8000FFFE, 0x12347FFF, 0xFFFF8001, 0x7FFF5678);
    v.hi = kPairs[0].hi;
    v.lo = kPairs[0].lo;
    const auto compare = [&](const std::string& function, const std::string& plain, const Values& with_zero) {
        const Values got = run(m, function, v), wanted = run(m, plain, with_zero);
        expect(got.d, wanted.d, function);
        expect(got.hi, wanted.hi, function + ", HI");
        expect(got.lo, wanted.lo, function + ", LO");
    };
    for (const Operation& o : kOperations) {
        const std::string name = o.name, plain = o.form == Form::amount ? name + "_by_5" : name;
        Values zero = v;
        zero.x = {};
        if (o.form != Form::from) compare(name + "_first_zero", plain, zero);
        zero = v;
        zero.y = {};
        if (o.form == Form::two || o.form == Form::divide) compare(name + "_second_zero", plain, zero);
    }
}

TEST_CASE(every_amount_of_a_shift) {
    Machine m(kGuest, eei_module);
    Values v;
    v.d = kGarbage;
    v.x = words(0x80017FFE, 0x7FFF8000, 0x12345678, 0xFEDCBA98);
    for (unsigned n = 0; n < 32; ++n) {
        const std::string by = "_by_" + std::to_string(n);
        // By multiplication and division, a lane at a time: a halfword uses four bits of the amount
        const int64_t half = int64_t(1) << (n & 15), word = int64_t(1) << n;
        const auto down = [](int64_t value, int64_t divisor) { return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor); };
        Reg128 left16 = {}, right16 = {}, signed16 = {}, left32 = {}, right32 = {}, signed32 = {};
        for (unsigned i = 0; i < 8; ++i) {
            left16.u16[i] = uint16_t(int64_t(v.x.u16[i]) * half);
            right16.u16[i] = uint16_t(int64_t(v.x.u16[i]) / half);
            signed16.s16[i] = int16_t(down(v.x.s16[i], half));
        }
        for (unsigned i = 0; i < 4; ++i) {
            left32.u32[i] = uint32_t(uint64_t(v.x.u32[i]) * uint64_t(word));
            right32.u32[i] = uint32_t(int64_t(v.x.u32[i]) / word);
            signed32.s32[i] = int32_t(down(v.x.s32[i], word));
        }
        expect(run(m, "psllh" + by, v).d, left16, "psllh" + by);
        expect(run(m, "psrlh" + by, v).d, right16, "psrlh" + by);
        expect(run(m, "psrah" + by, v).d, signed16, "psrah" + by);
        expect(run(m, "psllw" + by, v).d, left32, "psllw" + by);
        expect(run(m, "psrlw" + by, v).d, right32, "psrlw" + by);
        expect(run(m, "psraw" + by, v).d, signed32, "psraw" + by);
    }
}

// tests/cpu/ee_simd/funnel.expected. rd held 1234abcd in both halves: "mfsa 1: 00000000 1234abcd 00000000 00000001"
TEST_CASE(the_shift_amount) {
    Machine m(kGuest, eei_module);
    const Reg128 before = words(0x1234ABCD, 0, 0x1234ABCD, 0);
    const auto amount = [&](const std::string& function, uint64_t x) {
        Values v;
        v.d = before;
        v.x = Reg128{{x, x}};
        const Values after = run(m, function, v);
        CHECK(after.d.u64[1] == before.u64[1]);
        CHECK(after.d.u64[0] == m.ctx.sa);
        return after.d.u64[0];
    };
    CHECK(amount("mtsa_mfsa", 0) == 0);                          // "mfsa 0", "mfsa 1", "mfsa 8", "mfsa 16: ... 00000000", "mfsa 0xFFFF: ... 0000000f", "mfsa C_S16_MAX: ... 0000000f"
    CHECK(amount("mtsa_mfsa", 1) == 1);
    CHECK(amount("mtsa_mfsa", 8) == 8);
    CHECK(amount("mtsa_mfsa", 16) == 0);
    CHECK(amount("mtsa_mfsa", 0xFFFF) == 15);
    CHECK(amount("mtsa_mfsa", 0x7FFF) == 15);
    CHECK(amount("mtsab_zero_1", 5) == 1);                       // "mtsab next to mfsa: ... (... 00000001)"
    CHECK(amount("mtsab_zero_15", 5) == 15);                     // "mtsab 15", "mtsab 16", "mtsab 17"
    CHECK(amount("mtsab_zero_16", 5) == 0);
    CHECK(amount("mtsab_zero_17", 5) == 1);
    CHECK(amount("mtsab_1", 4) == 5);                            // "mtsab 4 ^ 1", "mtsab 5 ^ 1"
    CHECK(amount("mtsab_1", 5) == 4);
    CHECK(amount("mtsab_minus_1", 3) == 12);
    CHECK(amount("mtsah_zero_1", 5) == 2);                       // "mtsah next to mfsa: ... (... 00000002)"
    CHECK(amount("mtsah_zero_7", 5) == 14);                      // "mtsah 7: ... 0000000e", "mtsah 8", "mtsah 9"
    CHECK(amount("mtsah_zero_8", 5) == 0);
    CHECK(amount("mtsah_zero_9", 5) == 2);
    CHECK(amount("mtsah_1", 4) == 10);                           // "mtsah 4 ^ 1: ... 0000000a", "mtsah 5 ^ 1: ... 00000008"
    CHECK(amount("mtsah_1", 5) == 8);
    CHECK(amount("mtsah_minus_1", 3) == 8);
    m.ctx.sa = 7;
    run(m, "mfsa_to_zero", {});
    CHECK_EQ(m.ctx.sa, 7u);
}

TEST_CASE(the_shift_over_two_registers) {
    Machine m(kGuest, eei_module);
    Values v;
    v.d = kGarbage;
    v.x = words(0x12345678, 0x9ABCDEF0, 0x11223344, 0xDEADBEEF);
    v.y = words(0xAABBCCDD, 0x12121212, 0xFFFFFFFF, 0x1337C0DE);
    const struct { uint32_t sa; Reg128 result; } recorded[] = {
        {0, words(0xAABBCCDD, 0x12121212, 0xFFFFFFFF, 0x1337C0DE)},                            // "qdsrv 0: 1337c0de ffffffff 12121212 aabbccdd"
        {1, words(0x12AABBCC, 0xFF121212, 0xDEFFFFFF, 0x781337C0)},                            // "qdsrv 1: 781337c0 deffffff ff121212 12aabbcc"
        {2, words(0x1212AABB, 0xFFFF1212, 0xC0DEFFFF, 0x56781337)},
        {3, words(0x121212AA, 0xFFFFFF12, 0x37C0DEFF, 0x34567813)},
        {4, words(0x12121212, 0xFFFFFFFF, 0x1337C0DE, 0x12345678)},
        {7, words(0xFFFFFF12, 0x37C0DEFF, 0x34567813, 0xBCDEF012)},
        {8, words(0xFFFFFFFF, 0x1337C0DE, 0x12345678, 0x9ABCDEF0)},
        {9, words(0xDEFFFFFF, 0x781337C0, 0xF0123456, 0x449ABCDE)},
        {15, words(0x34567813, 0xBCDEF012, 0x2233449A, 0xADBEEF11)},                           // "qdsrv 15: adbeef11 2233449a bcdef012 34567813"
    };
    for (const auto& r : recorded) {
        m.ctx.sa = r.sa;
        const std::string name = "qfsrv by " + std::to_string(r.sa);
        expect(run(m, "qfsrv", v).d, r.result, name);
        expect(run(m, "qfsrv_to_first", v).x, r.result, name + " over its first operand");
        expect(run(m, "qfsrv_to_second", v).y, r.result, name + " over its second operand");
        const Values nothing = run(m, "qfsrv_to_zero", v);
        expect(nothing.d, v.d, name + " to $0");
        CHECK_EQ(m.ctx.sa, r.sa);
    }
    // mtsa just before qfsrv, one register twice: "mtsa immediately before qfsrv: 78deadbe ef112233 449abcde f0123456"
    v.y = words(1, 0, 0, 0);
    expect(run(m, "rotate", v).d, words(0xF0123456, 0x449ABCDE, 0xEF112233, 0x78DEADBE), "rotate");
}

// tests/cpu/ee/lsu.expected: the middle one of three quadwords is what a0 points at
TEST_CASE(quadwords_in_memory) {
    Machine m(kGuest, eei_module);
    const uint32_t data = Machine::kData + 0x100;
    const Reg128 pattern[3] = {words(0x45678123, 0x9ABCDEF0, 0xDEADBEEF, 0xC0DE1337), words(0x23456789, 0xABCDEF01, 0xBEEFDEAD, 0xC0DEC0DE), words(0x8899AABB, 0xCCDDEEFF, 0x00112233, 0x44556677)};
    const auto fill = [&] { for (uint32_t k = 0; k < 3; ++k) std::memcpy(m.base() + data + 16 * k, &pattern[k], 16); };
    const auto at = [&](uint32_t k) { Reg128 r; std::memcpy(&r, m.base() + data + 16 * k, 16); return r; };
    Values v;
    v.d = kGarbage;
    v.x = Reg128{{data + 16, 0x1111222233334444ull}};
    v.y = words(0xABCD4321, 0xFFFFFFFF, 0x1339, 0x133A);
    fill();
    const struct { const char* offset; uint32_t quadword; } places[] = {{"_0", 1}, {"_16", 2}, {"_minus_16", 0}, {"_11", 1}};         // "lq +11: c0dec0de beefdead abcdef01 23456789": the low bits do not count
    for (const auto& p : places) {
        expect(run(m, std::string("lq") + p.offset, v).d, pattern[p.quadword], std::string("lq") + p.offset);
        run(m, std::string("sq") + p.offset, v);
        for (uint32_t k = 0; k < 3; ++k) expect(at(k), k == p.quadword ? v.y : pattern[k], std::string("sq") + p.offset + ", quadword " + std::to_string(k));      // "sq +11: 0000133a 00001339 ffffffff abcd4321"
        fill();
    }
    expect(run(m, "lq_to_zero", v).d, v.d, "lq $0");
    expect(run(m, "lq_over_its_address", v).x, pattern[1], "lq a0, 0(a0)");
    run(m, "sq_zero", v);
    expect(at(0), pattern[0], "sq $0, the quadword before");
    expect(at(1), Reg128{}, "sq $0");
    expect(at(2), pattern[2], "sq $0, the quadword after");

    v.x = pattern[1];
    v.y = pattern[2];
    const Values saved = run(m, "saved_registers", v);
    expect(saved.d, pattern[2], "a register back from the stack");
    expect(m.ctx.r[3], pattern[1], "the other one");
    expect(saved.x, Reg128{}, "por a0, $0, $0");
}

TEST_CASE(loops) {
    Machine m(kGuest, eei_module);
    const uint32_t from = Machine::kData, to = Machine::kData + 0x1000;
    uint32_t seed = 1;
    std::vector<int16_t> x(512), y(512);
    for (std::vector<int16_t>* const list : {&x, &y}) for (int16_t& h : *list) { seed = seed * 1103515245u + 12345u; h = int16_t(uint16_t(seed >> 16)); }
    std::memcpy(m.base() + from, x.data(), 1024);
    m.call("copy_quadwords", to, from, 64);
    CHECK(std::memcmp(m.base() + to, x.data(), 1024) == 0);
    CHECK_EQ(m.read<uint32_t>(to + 1024), 0u);
    std::memcpy(m.base() + to, y.data(), 1024);
    uint32_t sum = 0;
    for (size_t k = 0; k < x.size(); ++k) sum += uint32_t(int32_t(x[k]) * int32_t(y[k]));
    CHECK_EQ(m.call("dot_product", from, to, 512), sum);
}

TEST_MAIN_BEGIN
RUN(recorded_arithmetic);
RUN(recorded_comparisons);
RUN(recorded_logic_and_shifts);
RUN(recorded_shuffles);
RUN(recorded_parallel_multiplications);
RUN(recorded_multiplications);
RUN(every_operation_has_a_record);
RUN(zero_as_an_operand);
RUN(every_amount_of_a_shift);
RUN(the_shift_amount);
RUN(the_shift_over_two_registers);
RUN(quadwords_in_memory);
RUN(loops);
TEST_MAIN_END
