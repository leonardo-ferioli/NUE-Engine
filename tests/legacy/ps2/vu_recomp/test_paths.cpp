// Programs written for what the translator has to know about paths (path_programs.hpp): flags and quotients that depend on the way a program came, returns, jumps to places nobody told it, programs that go on where they
// ended, code around the end of the memory, packets that hold a program up. Each through the interpreter and its translation from the same registers and memory; and where the answer is known, against it.
#include "path_programs.hpp"
#include "side_by_side.hpp"
#include "vu_paths.h"

#include <algorithm>
#include <chrono>
#include <filesystem>

#include "nue_legacy/ps2/vu_recomp/programs.hpp"

using namespace vu_test;

namespace {

constexpr uint32_t kLimit = 1u << 16;

// Loaded in both units, with registers that are the same in every run
struct Loaded : SideBySide {
    PathProgram path;
    explicit Loaded(const char* name) : SideBySide(path_program(name).unit, vu_paths_programs), path(path_program(name)) {
        load(path.program, path.at);
        for (uint32_t n = 1; n < 32; ++n) registers.vf[n] = floats(float(n), -float(n), 0.5f * float(n), 1.0f);
        registers.q.u32 = kFour;
        registers.p.u32 = kEight;
        data.resize(0x4000);
    }
    void set_quad(uint32_t quadword, const Vec4& v) { std::memcpy(data.data() + quadword * 16, &v, 16); }
    // Both ways, compared
    Run both(const std::string& what, uint32_t limit = kLimit) { return both_from(path.at, what, limit); }
    Run both_from(uint32_t start, const std::string& what, uint32_t limit = kLimit) {
        const Run plain = interpreted(start, limit), fast = translated(start, limit);
        EXPECT_SAME(plain, fast, path.name + ", " + what);
        return fast;
    }
};

}  // namespace

TEST_CASE(flags_of_the_way_a_program_came) {
    Loaded s("flags");
    s.registers.vf[1] = same(kOne);
    s.registers.vf[2] = same(kMinus1);
    s.registers.vf[3] = same(kHalf);
    const Run straight = s.both("straight on");
    s.registers.vi[1] = 1;
    const Run other = s.both("the other way");
    // Three pairs behind 1 - -1 it is still 1 + -1 that is seen; on the other way -1 + -1 has been there for four
    CHECK_EQ(straight.registers.vi[2], 0x000F);
    CHECK_EQ(straight.registers.vi[5], 0x0000);
    CHECK_EQ(other.registers.vi[2], 0x00F0);
    CHECK_EQ(other.registers.vi[5], 0x00F0);
    CHECK_EQ(straight.registers.vi[3] & 0x3CF, 0x040);           // a zero that stays, and nothing in the last sum
    CHECK_EQ(other.registers.vi[3] & 0x3CF, 0x0C2);
    CHECK(straight.registers.vi[4] != straight.registers.vi[7] && other.registers.vi[4] == other.registers.vi[7]);                       // the second CLIP comes in between
    CHECK_EQ(s.without_translation, 0u);
}

TEST_CASE(quotients_early_and_in_time) {
    Loaded s("quotient");
    s.registers.vf[1] = same(kTwo);
    const Run r = s.both("once");
    EXPECT_VECTOR(r.registers.vf[2], same(kEight), "one cycle early: the old Q, 4");
    EXPECT_VECTOR(r.registers.vf[3], same(kOne), "in time: 1 / 2");
    Loaded loop("quotient_in_a_loop");
    loop.both("five rounds");
    loop.registers.vf[1] = same(0);
    CHECK_EQ(loop.both("divisions by zero").registers.vi[4] & 0x820, 0x820);
    CHECK_EQ(s.without_translation + loop.without_translation, 0u);
}

TEST_CASE(calls_and_returns) {
    Loaded s("subroutine");
    const Run r = s.both("two calls");
    CHECK_EQ(r.registers.vi[4], 1 + 3);
    CHECK_EQ(r.registers.vi[5], 2);
    CHECK_EQ(s.without_translation, 0u);
}

TEST_CASE(jumps_through_a_table) {
    Loaded s("table");
    for (uint32_t n = 0; n < kCases; ++n) s.set_quad(n, bits((kFirstCase + n * kCaseBytes) / 8, 0, 0, 0));
    s.set_quad(kCases, bits(0x2000 / 8, 0, 0, 0));               // to nothing but zeros, and around the memory to the program
    // The last case is one that the port has not seen: from the jump on it is interpreted, with the flags and the quotient that were on their way. The first time that is told, the second time also written down
    namespace fs = std::filesystem;
    const fs::path folder = fs::path(NUE_VU_GUEST_DIR_vu_paths) / "collected";
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    for (const bool collect : {false, true}) {
        if (collect) nue::legacy::ps2::vu_recomp::collect_targets(folder.string());
        for (uint32_t n = 0; n < kCases; ++n) {
            s.registers.vi[2] = uint16_t(n);
            CHECK_EQ(s.both("case " + std::to_string(n)).registers.vi[4], n + 1);
        }
    }
    nue::legacy::ps2::vu_recomp::collect_targets("");
    s.registers.vi[2] = uint16_t(kCases);
    s.both("somewhere else", 3000);
    CHECK_EQ(s.without_translation, 0u);
    unsigned files = 0;
    std::string text;
    for (fs::directory_iterator it(folder, ignored), end; !ignored && it != end; it.increment(ignored)) {
        CHECK(it->path().extension() == ".targets");
        ++files;
        if (std::FILE* const f = std::fopen(it->path().string().c_str(), "rb")) {
            char part[64];
            text.append(part, std::fread(part, 1, sizeof part, f));
            std::fclose(f);
        }
    }
    CHECK_EQ(files, 1u);
    char wanted[16];
    std::snprintf(wanted, sizeof wanted, "%04x\n", kFirstCase + kKnownCases * kCaseBytes);
    CHECK_STR(text.c_str(), wanted);
}

TEST_CASE(code_around_the_end_of_the_memory) {
    Loaded s("around_the_end");
    s.both("once");
    s.registers.vi[1] = 0xF800;                                  // negative for two rounds
    const Run r = s.both("again from the end");
    CHECK(r.registers.vi[2] > 2);
    CHECK_EQ(s.without_translation, 0u);
}

TEST_CASE(programs_that_go_on_where_they_ended) {
    Loaded s("goes_on");
    uint32_t start = s.path.at;
    for (int n = 0; n < 5; ++n) {
        const Run r = s.both_from(start, "start " + std::to_string(n));
        s.registers = r.registers;
        start = r.next;
    }
    CHECK_EQ(s.registers.vi[1], 1 + 0x10 + 1 + 0x10 + 1 + 0x10 + 1 + 0x10 + 1);
    CHECK_EQ(s.without_translation, 0u);
}

TEST_CASE(packets_hold_a_program_up) {
    Loaded s("packets");
    std::vector<uint32_t> cycles;
    for (uint32_t length = 1; length < 80; ++length) {
        s.set_quad(0x10, bits((length - 1) | 0x8000, 2u << 26, 0, 0));       // IMAGE
        for (const uint32_t other : {1u, 5u, 40u}) {
            s.set_quad(0x100, bits((other - 1) | 0x8000, 2u << 26, 0, 0));
            const Run r = s.both("packets of " + std::to_string(length) + " and " + std::to_string(other));
            CHECK_EQ(r.sent.size(), size_t(4));
            cycles.push_back(r.cycles);
        }
    }
    CHECK(*std::max_element(cycles.begin(), cycles.end()) >= 2 * (79 + 40 + 79));
    Loaded last("a_packet_at_the_end");
    last.set_quad(0x10, bits(0x8007, 2u << 26, 0, 0));
    CHECK_EQ(last.both("the last pair").sent.size(), size_t(2));
    CHECK_EQ(s.without_translation + last.without_translation, 0u);
}

TEST_CASE(limits_that_are_reached) {
    Loaded s("packets");
    s.set_quad(0x10, bits(0x8010, 2u << 26, 0, 0));
    s.set_quad(0x100, bits(0x8003, 2u << 26, 0, 0));
    const uint32_t cycles = s.both("to its end").cycles;
    for (uint32_t limit = 1; limit <= cycles; ++limit) s.both("limit " + std::to_string(limit), limit);
}

// vcallms: the program runs on the registers of the EE's coprocessor 2, and everything it did comes back
TEST_CASE(unit_0_and_coprocessor_2) {
    using nue::legacy::ps2::EeContext;
    PathProgram path = path_program("of_unit_0");
    std::vector<uint8_t> code(0x1000), data(0x1000);
    const std::vector<uint32_t>& words = path.program.words();
    std::memcpy(code.data() + path.at, words.data(), words.size() * 4);
    for (uint32_t n = 0; n < 32; ++n) {
        const Vec4 v = floats(float(n) + 0.25f, 3.0f - float(n), float(n * n), 1.0f);
        std::memcpy(data.data() + 16 * n, &v, 16);
    }
    std::vector<uint8_t> other_code(0x4000), other_data(0x4000);
    EeContext after[2];
    VuRegisters unit1[2];
    uint32_t cycles[2] = {}, missing = 0;
    for (int way = 0; way < 2; ++way) {
        VectorUnit one(1, other_code, other_data), zero(0, code, data);
        zero.unit1 = &one;
        zero.itop = 6;
        if (way == 1) zero.add_natives(vu_paths_programs);
        zero.met = [&](uint32_t, uint32_t, std::span<const uint8_t>) { missing += uint32_t(way); };
        EeContext ctx;
        ctx.vf[0] = floats(0, 0, 0, 1);
        ctx.vf[1] = floats(1, 2, 0, 0);
        ctx.vf[2] = floats(0, 1, 3, 0);
        ctx.vf[3] = floats(4, 0, 1, 0);
        ctx.vf[4] = floats(5, 6, 7, 1);
        ctx.vf[12] = floats(0, 0, 0, 0);
        ctx.vi[2] = 3;
        ctx.vu_status = 0xFC0;
        ctx.vu_r = kOne;
        zero.take(ctx);
        cycles[way] = zero.run(path.at, kLimit);
        zero.give(ctx);
        after[way] = ctx;
        unit1[way] = one.registers;
    }
    CHECK_EQ(missing, 0u);
    CHECK_EQ(cycles[0], cycles[1]);
    CHECK_EQ(after[1].vi[1], 0);
    CHECK_EQ(after[1].vi[2], 3 + 6);
    CHECK(std::memcmp(after[0].vf, after[1].vf, sizeof after[0].vf) == 0 && std::memcmp(after[0].vi, after[1].vi, sizeof after[0].vi) == 0);
    CHECK(after[0].vu_status == after[1].vu_status && after[0].vu_mac == after[1].vu_mac && after[0].vu_clip == after[1].vu_clip && after[0].vu_tpc == after[1].vu_tpc);
    CHECK(equal(after[0].vacc, after[1].vacc) && after[0].vacc_over == after[1].vacc_over && after[0].vu_q.u32 == after[1].vu_q.u32);
    CHECK(same_registers(unit1[0], unit1[1]) && same_flags(unit1[0], unit1[1]));
    EXPECT_VECTOR(unit1[1].vf[5], after[1].vf[12], "vf5 of unit 1");
    EXPECT_VECTOR(after[1].vf[13], after[1].vf[12], "and read back from there");
}

// Without a unit 1 the window is there too, and what is written to it stays until the next program
TEST_CASE(unit_0_alone) {
    PathProgram path = path_program("of_unit_0");
    std::vector<uint8_t> code(0x1000), data(0x1000, uint8_t(0x3E));
    const std::vector<uint32_t>& words = path.program.words();
    std::memcpy(code.data() + path.at, words.data(), words.size() * 4);
    VectorUnit zero(0, code, data);
    zero.add_natives(vu_paths_programs);
    zero.itop = 2;
    zero.registers.vf[1] = same(kTwo);
    zero.run(path.at, kLimit);
    EXPECT_VECTOR(zero.registers.vf[13], zero.registers.vf[12], "a register that nobody else sees");
    CHECK(!equal(zero.registers.vf[13], same(0)));
}

// One number in the code is another: that is another program, and it is interpreted
TEST_CASE(code_that_is_not_what_was_translated) {
    Loaded s("quotient");
    const uint32_t word = MULq(xyzw, 4, 1).word;
    std::memcpy(s.code().data() + s.path.at + 7 * 8 + 4, &word, 4);
    s.changed(s.path.at + 7 * 8 + 4, 4);
    s.registers.vf[1] = same(kTwo);
    const Run r = s.both("another register");
    EXPECT_VECTOR(r.registers.vf[4], same(kOne), "the program that is there");
    CHECK_EQ(s.without_translation, 1u);
}

// A memory of another size than the console's: a translation cannot know it, and leaves everything to the interpreter's rules
TEST_CASE(a_memory_of_another_size) {
    Loaded s("subroutine");
    const Run wanted = s.both("as it is");
    std::vector<uint8_t> small(0x2000);
    VectorUnit u(1, s.code(), small);
    u.add_natives(vu_paths_programs);
    u.registers = s.registers;
    CHECK_EQ(u.run(s.path.at, kLimit), wanted.cycles);
    CHECK(same_registers(u.registers, wanted.registers) && same_flags(u.registers, wanted.registers));
}

// Not a test but a number, for the README: how long the same work takes both ways
TEST_CASE(how_fast_it_is) {
    Loaded s("quotient_in_a_loop");
    double seconds[2] = {};
    uint64_t cycles = 0;
    for (int way = 0; way < 2; ++way) {
        VectorUnit u(1, s.code(), s.data);
        if (way == 1) u.add_natives(vu_paths_programs);
        const auto begin = std::chrono::steady_clock::now();
        for (int n = 0; n < 20000; ++n) {
            u.registers = s.registers;
            cycles += u.run(s.path.at, kLimit);
        }
        seconds[way] = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    }
    std::printf("  %llu cycles each way: interpreted %.1f ns a cycle, translated %.1f ns\n", static_cast<unsigned long long>(cycles / 2), seconds[0] * 1e9 / double(cycles / 2), seconds[1] * 1e9 / double(cycles / 2));
}

TEST_MAIN_BEGIN
RUN(flags_of_the_way_a_program_came);
RUN(quotients_early_and_in_time);
RUN(calls_and_returns);
RUN(jumps_through_a_table);
RUN(code_around_the_end_of_the_memory);
RUN(programs_that_go_on_where_they_ended);
RUN(packets_hold_a_program_up);
RUN(limits_that_are_reached);
RUN(unit_0_and_coprocessor_2);
RUN(unit_0_alone);
RUN(code_that_is_not_what_was_translated);
RUN(a_memory_of_another_size);
RUN(how_fast_it_is);
TEST_MAIN_END
