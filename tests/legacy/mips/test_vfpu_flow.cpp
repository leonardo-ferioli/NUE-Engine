// The PSP's vector unit in a program (make_vfpu_flow.cpp): prefixes that wait at a label, go through a call, are set in a slot or seen by the host; loads and stores at every place and alignment; the control registers;
// the branches; results over their operands; random numbers; and sums in the unit's own rounding while coprocessor 1 has another one. What is expected is worked out by hand here, or by vfpu_reference.hpp.
#include "vfpu_flow.h"

#include "mips/asm/vfpu.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"
#include "vfpu_reference.hpp"

#include <functional>
#include <string>
#include <vector>

using namespace nue::legacy::mips::test;
using vfpu_reference::place;
using vfpu_reference::raw;
using vfpu_reference::real;

struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
class Machine {
    using Pipeline = PipelineMachine<PspEnv>;
    Pipeline machine_{NUE_GUEST_DIR_vfpu_flow "/vfpu_flow.nmp", vflow_module};
public:
    static constexpr uint32_t kBlock = Pipeline::kData, kOut = 256;
    Machine() { reset(); }
    AllegrexContext& ctx = machine_.ctx;
    std::vector<Pipeline::Event>& syscalls = machine_.syscalls;
    std::function<void(AllegrexContext&)>& at_syscall = machine_.at_syscall;
    void reset() { nue::legacy::mips::ops::vfpu::reset_control(ctx); }
    template <class... A> uint32_t call(const char* name, A... arguments) { return machine_.call(name, arguments...); }
    uint32_t word(uint32_t at) { return machine_.read<uint32_t>(kBlock + at); }
    void set(uint32_t at, uint32_t v) { machine_.write<uint32_t>(kBlock + at, v); }
    void set_float(uint32_t at, float v) { machine_.write<float>(kBlock + at, v); }
};

// Calls one of the functions that take a number and leave three
static void leaves(Machine& m, const char* name, float x, uint32_t argument, float first, float second, float third) {
    m.set_float(0, x);
    m.call(name, Machine::kBlock, argument);
    const uint32_t got[3] = {m.word(Machine::kOut), m.word(Machine::kOut + 4), m.word(Machine::kOut + 8)}, wanted[3] = {raw(first), raw(second), raw(third)};
    for (unsigned k = 0; k < 3; ++k) {
        if (got[k] != wanted[k]) std::printf("  %s(%g, %u): %g in place %u instead of %g\n", name, double(x), unsigned(argument), double(real(got[k])), k, double(real(wanted[k])));
        CHECK_EQ(got[k], wanted[k]);
    }
}

TEST_CASE(prefixes) {
    Machine m;
    for (unsigned round = 0; round < 2; ++round) {                                       // the second time after whatever the first one left
        leaves(m, "straight", 3, 0, -3, 3, 2);
        leaves(m, "at_label", 3, 1, -3, 3, 0);
        leaves(m, "at_label", 3, 0, 3, 3, 0);
        leaves(m, "at_label", -5, 1, 5, -5, 0);
        leaves(m, "loop", 3, 0, 3, 0, 0);
        leaves(m, "loop_slot", 3, 0, -3, 3, 6);
        leaves(m, "over_call", 3, 0, -3, 3, 0);
        leaves(m, "from_call", 3, 0, -3, 0, 0);
        leaves(m, "in_slot", 3, 0, -3, 3, 0);
        leaves(m, "past_branch", 3, 0, -3, 3, 0);
        leaves(m, "past_branch", -3, 0, 3, 3, 0);
        leaves(m, "likely", -3, 0, 0, 3, 0);
        leaves(m, "likely", -3, 1, 3, 0, 0);
        leaves(m, "likely", 3, 1, -3, 0, 0);
        leaves(m, "written", 3, 0, -3, 3, 0);
        leaves(m, "written", -3, 0, 3, 3, 0);
        leaves(m, "two_kinds", -3, 1, 1, -6, 0);
        leaves(m, "two_kinds", -0.25f, 1, 0.5f, -0.5f, 0);
        leaves(m, "two_kinds", -3, 2, 0, -6, 0);
        CHECK_EQ(m.ctx.vfpu_control[0], 0xE4u);
        CHECK_EQ(m.ctx.vfpu_control[1], 0xE4u);
        CHECK_EQ(m.ctx.vfpu_control[2], 0u);
    }
}

TEST_CASE(who_sees_a_prefix) {
    Machine m;
    using namespace nue::legacy::mips::test::vfpu;
    const uint32_t minus_all = source(minus(X), minus(Y), minus(Z), minus(W)), absolute_all = source(absolute(X), absolute(Y), absolute(Z), absolute(W));
    uint32_t seen = 0;
    bool changes = false;
    m.at_syscall = [&](AllegrexContext& ctx) {
        seen = ctx.vfpu_control[0];
        if (m.syscalls.back().code == 1) ctx.vfpu_control[0] = minus_all;                // as if the prefix had been waiting for a long time
        else if (changes) ctx.vfpu_control[0] = absolute_all;
    };
    leaves(m, "forgotten", 3, 0, 3, 3, 3);
    leaves(m, "system_call", 3, 0, -3, 0, 0);
    CHECK_EQ(seen, minus_all);
    changes = true;
    leaves(m, "system_call", -3, 0, 3, 0, 0);
    CHECK_EQ(m.syscalls.size(), size_t(3));

    m.set_float(0, 3);
    m.call("seen", Machine::kBlock);
    CHECK_EQ(m.word(Machine::kOut + 16), 0xF00FFu);
    CHECK_EQ(m.word(Machine::kOut + 20), 0x12345u);
    CHECK_EQ(m.word(Machine::kOut + 24), 0x634u);
    CHECK_EQ(m.word(Machine::kOut + 28), 0xF00FFu);
    CHECK_EQ(m.word(Machine::kOut + 32), 0xE4u);
    CHECK_EQ(m.word(Machine::kOut), 0x80000000u);                                        // lane w of a single is 0, negated

    const float quad[4] = {2, 7, -3, -4};
    for (uint32_t k = 0; k < 4; ++k) m.set_float(4 * k, quad[k]);
    m.call("loads_ignore", Machine::kBlock);
    for (uint32_t k = 0; k < 4; ++k) CHECK_EQ(m.word(Machine::kOut + 4 * k), raw(quad[k]));
    const float moved[4] = {2, 1, 1, -4};
    for (uint32_t k = 0; k < 4; ++k) CHECK_EQ(m.word(Machine::kOut + 16 + 4 * k), raw(moved[k]));
}

TEST_CASE(loads_and_stores) {
    Machine m;
    const auto value = [](uint32_t k) { return 0x01000193u * (k + 1) ^ 0x7F800001u; };                                                 // any bits: a NaN goes through as it is
    for (const char* const name : {"singles", "moves"}) {
        for (uint32_t k = 0; k < 128; ++k) m.set(4 * k, value(k));
        for (uint32_t k = 0; k < 128; ++k) m.set(512 + 4 * k, 0);
        m.call(name, Machine::kBlock);
        for (uint32_t k = 0; k < 128; ++k) {
            CHECK_EQ(raw(m.ctx.v[place(k, 1, 0)]), value(k));
            CHECK_EQ(m.word(512 + 4 * k), value(k));
        }
    }
    for (unsigned reg = 0; reg < 64; ++reg) {
        for (float& v : m.ctx.v) v = real(0xDEADBEEF);
        for (uint32_t k = 0; k < 16; ++k) m.set(4 * k, value(k + reg));
        m.call(("quad_" + std::to_string(reg)).c_str(), Machine::kBlock);
        unsigned touched = 0;
        for (const float& v : m.ctx.v) touched += raw(v) != 0xDEADBEEF;
        CHECK_EQ(touched, 4u);
        for (uint32_t k = 0; k < 4; ++k) {
            CHECK_EQ(raw(m.ctx.v[place(reg, 4, k)]), value(4 + k + reg));
            CHECK_EQ(m.word(32 + 4 * k), value(4 + k + reg));
            CHECK_EQ(m.word(48 + 4 * k), value(12 + k + reg));                           // nothing behind it
        }
    }
}

TEST_CASE(halves_of_a_quad) {
    Machine m;
    const auto old = [](uint32_t k) { return 0xA0u + k; };
    const auto there = [](uint32_t k) { return 0xB0u + k; };
    for (const bool row : {false, true}) for (uint32_t word = 0; word < 4; ++word) for (const char* const name : {"lvl", "lvr", "svl", "svr"}) {
        const bool left = name[2] == 'l', stores = name[0] == 's';
        for (uint32_t k = 0; k < 4; ++k) m.set(4 * k, old(k));
        for (uint32_t k = 0; k < 12; ++k) m.set(64 + 4 * k, there(k));                    // three quads, the middle one is meant
        m.call((std::string(name) + (row ? "_row" : "_column")).c_str(), Machine::kBlock, Machine::kBlock + 64 + 16 + 4 * word - 8);
        // The left half: the words up to the address are the end of the vector. The right half: those from the address on are its begin
        for (uint32_t k = 0; k < 4; ++k) {
            uint32_t in_register = old(k), in_memory = there(4 + k);
            if (!stores && left && k >= 3 - word) in_register = there(4 + k - (3 - word));
            if (!stores && !left && k <= 3 - word) in_register = there(4 + k + word);
            if (stores && left && k <= word) in_memory = old(k + 3 - word);
            if (stores && !left && k >= word) in_memory = old(k - word);
            if (!stores) CHECK_EQ(m.word(Machine::kOut + 4 * k), in_register);
            CHECK_EQ(m.word(64 + 16 + 4 * k), in_memory);
            CHECK_EQ(m.word(64 + 4 * k), there(k));
            CHECK_EQ(m.word(64 + 32 + 4 * k), there(8 + k));
        }
    }
    for (uint32_t from = 0; from < 4; ++from) for (uint32_t to = 0; to < 4; ++to) {
        for (uint32_t k = 0; k < 24; ++k) m.set(4 * k, there(k));
        m.call("unaligned", Machine::kBlock, Machine::kBlock + 4 * from, Machine::kBlock + 48 + 4 * to);
        for (uint32_t k = 0; k < 12; ++k) CHECK_EQ(m.word(48 + 4 * k), k >= to && k < to + 4 ? there(from + k - to) : there(12 + k));
    }
}

TEST_CASE(control_registers) {
    Machine m;
    for (const uint32_t written : {0xFFFFFFFFu, 0x12345678u, 0u}) {
        m.reset();
        m.set(0, written);
        m.set(4, ~written);
        m.call("control", Machine::kBlock);
        for (unsigned pass = 0; pass < 2; ++pass) for (uint32_t k = 0; k < 16; ++k) {
            const uint32_t v = pass ? ~written : written;
            const uint32_t wanted = k < 2 ? v & 0xFFFFF : k == 2 ? v & 0xFFF : k == 3 ? v & 0x3F : k == 4 ? v : k < 7 ? 0 : k == 7 ? 0x7772CEAB : 0x3F800000 | (v & 0xFFFFF);
            CHECK_EQ(m.word(Machine::kOut + 64 * pass + 4 * k), wanted);
        }
        CHECK_EQ(m.word(Machine::kOut + 128), 0u);
    }
}

TEST_CASE(branches) {
    Machine m;
    const struct { const char* name; bool when, likely; } kinds[] = {{"bvf", false, false}, {"bvt", true, false}, {"bvfl", false, true}, {"bvtl", true, true}};
    for (const auto& kind : kinds) for (uint32_t conditions = 0; conditions < 64; ++conditions) {
        uint32_t wanted = 0;
        for (unsigned k = 0; k < 8; ++k) {
            const bool taken = ((conditions >> k & 1) != 0) == kind.when;                 // 6 and 7 are never set
            wanted |= (taken ? 1u << k : 0u) | (taken || !kind.likely ? 0x100u << k : 0u);
        }
        CHECK_EQ(m.call(kind.name, conditions), wanted);
    }
    const struct { float a[3], b[3]; uint32_t order; } rows[] = {{{1, 2, 3}, {2, 3, 4}, 0}, {{1, 2, 3}, {2, 2, 4}, 1}, {{1, 2, 3}, {0, 0, 3.5f}, 1}, {{1, 2, 3}, {1, 2, 3}, 2}};
    for (const auto& r : rows) {
        for (uint32_t k = 0; k < 3; ++k) { m.set_float(4 * k, r.a[k]); m.set_float(16 + 4 * k, r.b[k]); }
        CHECK_EQ(m.call("order", Machine::kBlock), r.order);
    }
}

// A result over its operands, in every way that rows and columns can cross
TEST_CASE(overlaps) {
    using namespace nue::legacy::mips::test::vfpu;
    Machine m;
    struct Case { std::string name, op; unsigned n; int extra; unsigned vd, vs, vt; };
    std::vector<Case> cases = {
        {"over_row", "vadd", 4, 0, C(0, 1), R(0, 0, 2), C(0, 1)}, {"over_shifted", "vmul", 3, 0, C(0, 2, 1), C(0, 2, 0), R(0, 1, 3)}, {"over_scale", "vscl", 4, 0, R(0, 0, 1), R(0, 0, 1), S(0, 2, 1)},
        {"over_quaternion", "vqmul", 4, 0, C(0, 0), C(0, 0), C(1, 0)}, {"over_product", "vmmul", 4, 0, M(0), E(0), M(1)}, {"over_square", "vmmul", 3, 0, M(0, 1, 1), M(0, 1, 1), M(0, 1, 1)},
        {"over_transposed", "vmmov", 4, 0, E(0), M(0), 0}, {"over_transform", "vtfm", 4, 0, R(0, 0, 3), E(0), R(0, 0, 3)}, {"over_pairs", "vmmov", 2, 0, M(0, 2, 2), E(0, 0, 2), 0},
        {"over_wrapped", "vmmov", 4, 0, M(0, 1, 2), M(1, 3, 0), 0}, {"over_unpacked", "vuc2ifs", 1, 0, R(0, 0, 0), S(0, 2, 0), 0}};
    for (unsigned lane = 0; lane < 4; ++lane) for (const int places : {0x01, 0x04, 0x1E, 0x0A}) cases.push_back({"rotation_" + std::to_string(lane) + "_" + std::to_string(places), "vrot", 4, places, C(0, 3), S(0, 3, lane), 0});
    for (const Case& c : cases) for (unsigned round = 0; round < 6; ++round) {
        vfpu_reference::Unit unit;
        for (uint32_t k = 0; k < 32; ++k) {
            unit.v[k] = raw(float(int((k * 7 + round * 5) % 23) - 11) / (c.op == "vrot" ? 8.0f : 1.0f));
            m.set(4 * k, unit.v[k]);
        }
        unit.run(c.op, c.n, c.extra, c.vd, c.vs, c.vt);
        m.call(c.name.c_str(), Machine::kBlock);
        bool same = true;
        for (uint32_t k = 0; k < 16; ++k) same = same && m.word(Machine::kOut + 4 * k) == unit.v[k];
        if (!same) std::printf("  %s, round %u\n", c.name.c_str(), round);
        CHECK(same);
    }
    // The angle is one lane of the row of the rotation: the console writes the sine first and takes the cosine of what is there then
    m.set_float(48, 0);
    m.set_float(52, 1);
    m.set_float(56, 0);
    m.set_float(60, 0);
    m.call("rotation_1_4", Machine::kBlock);                                             // the cosine in x, the sine in y, the angle in y: a quarter turn, and cos(sin(1)) = cos(1)
    CHECK_EQ(m.word(Machine::kOut + 52), raw(1.0f));
    CHECK_EQ(m.word(Machine::kOut + 48), 0x80000000u);
}

// Matrices against plain loops: columns of the result are the first matrix times the columns of the second one
TEST_CASE(matrices_by_hand) {
    Machine m;
    float a[4][4], b[4][4];                                                              // [column][row]
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) {
        a[c][r] = float((c * 5 + r * 3) % 11 - 4);
        b[c][r] = float((c * 7 + r * 2) % 13 - 6);
    }
    const auto load = [&] { for (uint32_t c = 0; c < 4; ++c) for (uint32_t r = 0; r < 4; ++r) { m.set_float(16 * c + 4 * r, a[c][r]); m.set_float(64 + 16 * c + 4 * r, b[c][r]); } };
    load();
    m.call("multiply", Machine::kBlock);
    for (uint32_t c = 0; c < 4; ++c) for (uint32_t r = 0; r < 4; ++r) {
        float sum = 0;
        for (uint32_t k = 0; k < 4; ++k) sum += a[k][r] * b[c][k];
        CHECK_EQ(m.word(Machine::kOut + 16 * c + 4 * r), raw(sum));
    }
    load();
    m.call("transform", Machine::kBlock);                                                // each column of a through b
    for (uint32_t c = 0; c < 4; ++c) for (uint32_t r = 0; r < 4; ++r) {
        float sum = 0;
        for (uint32_t k = 0; k < 4; ++k) sum += b[k][r] * a[c][k];
        CHECK_EQ(m.word(Machine::kOut + 16 * c + 4 * r), raw(sum));
    }
}

// The numbers were worked out outside of this program from the description of the three generators.
TEST_CASE(random_numbers) {
    Machine m;
    const uint32_t numbers[12] = {0x00094E24, 0x245A1029, 0xECF210C2, 0x91ABC47B, 0xCAD33038, 0x149D0E36, 0x4B48BD15, 0xCD66E757, 0x2A5DF2C4, 0x8215DEFA, 0xECC18B42, 0x445F46CA};
    const auto between = [](uint32_t n, uint32_t from) { return from | (n & 0x7FFFFF); };
    m.call("random", Machine::kBlock);
    const uint32_t wanted[12] = {numbers[3], numbers[2], numbers[1], numbers[0],                                                  // the last lane gets the first number
                                 between(numbers[6], 0x3F800000), between(numbers[5], 0x3F800000), between(numbers[4], 0x3F800000), between(numbers[11], 0x40000000),
                                 between(numbers[8], 0x40000000), between(numbers[7], 0x40000000), numbers[9], between(numbers[10], 0x3F800000)};
    for (uint32_t k = 0; k < 12; ++k) CHECK_EQ(m.word(Machine::kOut + 4 * k), wanted[k]);
    const uint32_t after[8] = {0x3F801E55, 0x3F803A3D, 0x3F800AD4, 0x3F80EE38, 0x3F8044EB, 0x3F80FF6F, 0x3F800002, 0x3F800004};
    for (unsigned k = 0; k < 8; ++k) CHECK_EQ(m.ctx.vfpu_control[8 + k], after[k]);

    m.set(0, 0x12345678);
    m.call("seeded", Machine::kBlock);
    const uint32_t seeded[8] = {0xA483C0E3, 0x9CB065E1, 0x632F0A9E, 0, 0xBF1481AD, 0x23A8E166, 0, 0};                                  // the second time the first number is not written
    for (uint32_t k = 0; k < 8; ++k) CHECK_EQ(m.word(Machine::kOut + 4 * k), seeded[k]);
    m.set(0, 0xFFFFFFFF);
    m.call("seeded", Machine::kBlock);
    CHECK_EQ(m.word(Machine::kOut + 8), 0x0002D24Fu);
    CHECK_EQ(m.word(Machine::kOut), 0xEA156854u);
}

TEST_CASE(its_own_rounding) {
    Machine m;
    // 1 + 2^-25, 3 + 2^-24 and the others are not numbers that a single can hold: each mode has a neighbour of its own
    const uint32_t a[4] = {0x3F800000, 0x40400001, 0xBF800001, 16777217}, b[4] = {0x33000000, 0x40400000, 0x3F800003, 0x40400000};
    vfpu_reference::Unit nearest;
    for (uint32_t k = 0; k < 4; ++k) {
        m.set(4 * k, a[k]);
        m.set(16 + 4 * k, b[k]);
        nearest.v[16 + k] = a[k];
        nearest.v[32 + k] = b[k];
    }
    nearest.run("vadd", 4, 0, 0, 4, 8);
    nearest.run("vsub", 4, 0, 1, 4, 8);
    nearest.run("vmul", 4, 0, 2, 4, 8);
    nearest.run("vdiv", 4, 0, 3, 4, 8);
    nearest.run("vi2f", 4, 0, 12, 4, 0);
    nearest.run("vscl", 4, 0, 13, 4, 8);
    nearest.run("vocp", 4, 0, 14, 4, 0);
    nearest.run("vmscl", 2, 0, 16, 4, 8);
    const uint32_t sums[4] = {0x3F800000, 0x3F800000, 0x3F800001, 0x3F800000};           // of the first pair in coprocessor 1: only upwards is there another number
    for (uint32_t mode = 0; mode < 4; ++mode) {
        m.call("rounding", Machine::kBlock, mode);
        for (uint32_t k = 0; k < 16; ++k) CHECK_EQ(m.word(Machine::kOut + 4 * k), nearest.v[k]);
        for (uint32_t k = 0; k < 12; ++k) CHECK_EQ(m.word(Machine::kOut + 64 + 4 * k), nearest.v[48 + k]);
        for (uint32_t k = 0; k < 2; ++k) CHECK_EQ(m.word(Machine::kOut + 112 + 4 * k), nearest.v[64 + k]);
        CHECK_EQ(m.word(Machine::kOut + 128), sums[mode]);
    }
}

TEST_MAIN_BEGIN
RUN(prefixes);
RUN(who_sees_a_prefix);
RUN(loads_and_stores);
RUN(halves_of_a_quad);
RUN(control_registers);
RUN(branches);
RUN(overlaps);
RUN(matrices_by_hand);
RUN(random_numbers);
RUN(its_own_rounding);
TEST_MAIN_END
