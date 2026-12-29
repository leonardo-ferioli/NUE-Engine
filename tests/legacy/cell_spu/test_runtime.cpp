// run(): a program that is translated as a whole, in part, or not at all comes to the same end; calls that come back somewhere else; stops in the middle; what missed() counts.
#include "test_runtime.hpp"

#include <array>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
// ---- The program: for each number of the mailbox, Fibonacci's by calling itself, with frames on the stack, and a hash over the sum.
constexpr uint32_t kProgram = 0x10000, kResult = 0x12000;
struct Labels { uint32_t fib, scramble, tag; };

Assembler program(uint32_t tag, Labels* labels = nullptr) {             // `tag` is a word behind the code, so that no two of these are the same program
    Assembler a(kProgram);
    const Label loop = a.label(), fib = a.label(), more = a.label(), scramble = a.label();
    a.i(Op::rdch, 81, RdInMbox);                                        // 0x10000: how many
    a.i(Op::il, 82, 0);                                                 // 0x10004
    a.bind(loop);
    a.i(Op::ori, 3, 81, 0);
    a.call(fib);
    a.i(Op::a, 82, 82, 3);                                              // 0x10010
    a.i(Op::ori, 3, 82, 0);
    a.call(scramble);
    a.i(Op::ori, 82, 3, 0);                                             // 0x1001C
    a.i(Op::ai, 81, 81, -1);
    a.to(Op::brnz, 81, loop);
    a.i(Op::stqa, 82, kResult);
    a.i(Op::wrch, WrOutMbox, 82);
    a.stop(0x102);                                                      // 0x10030
    a.skip_to(kProgram + 0x40);
    a.bind(fib);                                                        // 0x10040
    a.i(Op::cgti, 4, 3, 1);
    a.to(Op::brnz, 4, more);
    a.back();
    a.bind(more);
    a.i(Op::stqd, 0, 16, 1);
    a.i(Op::stqd, 1, -64, 1);
    a.i(Op::ai, 1, 1, -64);
    a.i(Op::stqd, 3, 32, 1);
    a.i(Op::ai, 3, 3, -1);
    a.call(fib);
    a.i(Op::stqd, 3, 48, 1);                                            // 0x10064
    a.i(Op::lqd, 3, 32, 1);
    a.i(Op::ai, 3, 3, -2);
    a.call(fib);
    a.i(Op::lqd, 4, 48, 1);                                             // 0x10074
    a.i(Op::a, 3, 3, 4);
    a.i(Op::ai, 1, 1, 64);
    a.i(Op::lqd, 0, 16, 1);
    a.back();
    a.bind(scramble);                                                   // 0x10088
    a.i(Op::shli, 4, 3, 13), a.i(Op::xor_, 3, 3, 4);
    a.i(Op::rotmi, 4, 3, -17), a.i(Op::xor_, 3, 3, 4);
    a.i(Op::shli, 4, 3, 5), a.i(Op::xor_, 3, 3, 4);
    a.back();
    const Label end = a.bound();
    a.word(tag);
    if (labels) *labels = {a.address(fib), a.address(scramble), a.address(end)};
    return a;
}
uint32_t answer(uint32_t numbers) {
    uint32_t sum = 0;
    for (uint32_t n = numbers; n; --n) {
        uint32_t x = 0, y = 1;
        for (uint32_t k = 0; k < n; ++k) { const uint32_t z = x + y; x = y, y = z; }
        sum += x;
        sum ^= sum << 13, sum ^= sum >> 17, sum ^= sum << 5;
    }
    return sum;
}

// ---- The same as nue_spu_recomp would write it. What is not in `there` does not exist: who wants to call it goes back to run().
enum Part : uint32_t { kStart, kAfterRead, kAfterFib, kAfterScramble, kEnd, kFib, kFibFirst, kFibSecond, kScramble, kParts };
constexpr std::array<uint32_t, kParts> kAddress = {0x10000, 0x10004, 0x10010, 0x1001C, 0x10030, 0x10040, 0x10064, 0x10074, 0x10088};
uint32_t there = 0;
std::array<int, kParts> entered;

SPU_FUNC(scramble) {
    ++entered[kScramble];
    ctx.r[4] = spu_shli(ctx.r[3], 13), ctx.r[3] = spu_xor(ctx.r[3], ctx.r[4]);
    ctx.r[4] = spu_rotmi(ctx.r[3], -17), ctx.r[3] = spu_xor(ctx.r[3], ctx.r[4]);
    ctx.r[4] = spu_shli(ctx.r[3], 5), ctx.r[3] = spu_xor(ctx.r[3], ctx.r[4]);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(fib) {
    switch (ctx.pc) {
        case 0x10064: ++entered[kFibFirst]; goto at_10064;
        case 0x10074: ++entered[kFibSecond]; goto at_10074;
        default: ++entered[kFib];
    }
    ctx.r[4] = spu_cgti(ctx.r[3], 1);
    if (!spu_not_zero(ctx.r[4])) SPU_GO(ctx.r[0].u32[3]);
    spu_store(ls, ctx.r[1].u32[3] + 16, ctx.r[0]);
    spu_store(ls, ctx.r[1].u32[3] - 64, ctx.r[1]);
    ctx.r[1] = spu_ai(ctx.r[1], -64);
    spu_store(ls, ctx.r[1].u32[3] + 32, ctx.r[3]);
    ctx.r[3] = spu_ai(ctx.r[3], -1);
    ctx.r[0] = spu_link(0x10064);
    if (!(there >> kFib & 1)) SPU_GO(0x10040);
    ctx.pc = 0x10040;
    SPU_CALL(fib, 0x10064);
at_10064:
    spu_store(ls, ctx.r[1].u32[3] + 48, ctx.r[3]);
    ctx.r[3] = spu_load(ls, ctx.r[1].u32[3] + 32);
    ctx.r[3] = spu_ai(ctx.r[3], -2);
    ctx.r[0] = spu_link(0x10074);
    if (!(there >> kFib & 1)) SPU_GO(0x10040);
    ctx.pc = 0x10040;
    SPU_CALL(fib, 0x10074);
at_10074:
    ctx.r[4] = spu_load(ls, ctx.r[1].u32[3] + 48);
    ctx.r[3] = spu_a(ctx.r[3], ctx.r[4]);
    ctx.r[1] = spu_ai(ctx.r[1], 64);
    ctx.r[0] = spu_load(ls, ctx.r[1].u32[3] + 16);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(start) {
    switch (ctx.pc) {
        case 0x10004: ++entered[kAfterRead]; goto at_10004;
        case 0x10010: ++entered[kAfterFib]; goto at_10010;
        case 0x1001C: ++entered[kAfterScramble]; goto at_1001C;
        case 0x10030: ++entered[kEnd]; goto at_10030;
        default: ++entered[kStart];
    }
    SPU_RDCH(ctx.r[81], RdInMbox, 0x10004);
at_10004:
    ctx.r[82] = spu_il(0);
at_10008:
    ctx.r[3] = spu_ori(ctx.r[81], 0);
    ctx.r[0] = spu_link(0x10010);
    if (!(there >> kFib & 1)) SPU_GO(0x10040);
    ctx.pc = 0x10040;
    SPU_CALL(fib, 0x10010);
at_10010:
    ctx.r[82] = spu_a(ctx.r[82], ctx.r[3]);
    ctx.r[3] = spu_ori(ctx.r[82], 0);
    ctx.r[0] = spu_link(0x1001C);
    if (!(there >> kScramble & 1)) SPU_GO(0x10088);
    ctx.pc = 0x10088;
    SPU_CALL(scramble, 0x1001C);
at_1001C:
    ctx.r[82] = spu_ori(ctx.r[3], 0);
    ctx.r[81] = spu_ai(ctx.r[81], -1);
    if (spu_not_zero(ctx.r[81])) goto at_10008;
    spu_store(ls, kResult, ctx.r[82]);
    SPU_WRCH(WrOutMbox, ctx.r[82].u32[3], 0x10030);
at_10030:
    SPU_STOP(0x102, 0x10034);
}
std::vector<SPUFuncMapping> functions(uint32_t parts) {
    std::vector<SPUFuncMapping> all;
    for (uint32_t p = 0; p < kParts; ++p) if (parts >> p & 1) all.push_back({kAddress[p], p == kScramble ? scramble : p == kFib || p == kFibFirst || p == kFibSecond ? fib : start});
    return all;
}
constexpr uint32_t kAll = (1u << kParts) - 1;

std::unique_ptr<Spu> ready(uint32_t tag, uint32_t numbers) {
    there = 0, entered = {};
    auto s = make(program(tag));
    s->machine.in = {numbers};
    return s;
}
// The interpreter alone, and how many instructions that is.
std::unique_ptr<Spu> interpreted(uint32_t tag, uint32_t numbers, uint64_t& steps) {
    auto s = ready(tag, numbers);
    s->ctx.pc = kProgram;
    for (steps = 0; !s->ctx.leave; ++steps) interpret(s->ctx, 1);
    return s;
}
}  // namespace

TEST_CASE(the_program) {
    Labels at{};
    program(0, &at);
    CHECK(at.fib == kAddress[kFib] && at.scramble == kAddress[kScramble] && at.tag == 0x100A4);
    uint64_t steps = 0;
    const auto s = interpreted(1, 7, steps);
    CHECK_EQ(s->ctx.leave, uint32_t(kStopped));
    CHECK(s->machine.out == std::vector<uint32_t>{answer(7)});
    CHECK_EQ(s->ctx.pc, 0x10034u);
    CHECK_EQ(s->word(1), 0x3FFF0u);
}

TEST_CASE(all_of_it) {
    uint64_t steps = 0;
    const auto want = interpreted(2, 9, steps);
    add("whole", program(2), functions(kAll));
    const uint64_t before = missed_sum();
    auto s = ready(2, 9);
    there = kAll;
    CHECK(s->run(kProgram) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK_EQ(missed_sum(), before);                                     // nothing was interpreted
    CHECK(entered[kStart] == 1 && entered[kAfterFib] == 0 && entered[kFibFirst] == 0);           // and nothing went back to run(): the functions call one another
    CHECK_EQ(entered[kScramble], 9);
    CHECK(s->ctx.image && std::string(s->ctx.image->name) == "whole" && s->ctx.base == 0);
}

TEST_CASE(none_of_it) {
    uint64_t steps = 0;
    const auto want = interpreted(3, 5, steps);
    const uint64_t before = missed_sum();
    auto s = ready(3, 5);
    CHECK(s->run(kProgram) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK_EQ(missed_sum() - before, steps);
    CHECK(s->ctx.image == nullptr);
    // One piece of code, from its first instruction to its last: the tag behind it is not reached.
    CHECK_EQ(missed_at(kProgram, 0xA4), steps);
    const std::vector<uint8_t> bytes = program(3).bytes();
    int found = 0;
    for (const Missed& m : missed()) found += m.address == kProgram && m.hash == code_hash(std::span(bytes).first(0xA4));
    CHECK_EQ(found, 1);

    s = ready(3, 5);                                                    // again: the same entry
    CHECK(s->run(kProgram) == kStopped);
    CHECK_EQ(missed_at(kProgram, 0xA4), 2 * steps);
}

// Every choice of places that have a function: 512 programs. What is missing is interpreted up to the next place, and nothing in the registers or the local store shows it.
TEST_CASE(any_part_of_it) {
    uint64_t steps = 0;
    interpreted(1000, 6, steps);
    int wrong = 0;
    for (uint32_t parts = 0; parts <= kAll; ++parts) {
        const uint32_t tag = 1000 + parts;
        add("part", program(tag), functions(parts));
        uint64_t same_steps = 0;
        const auto want = interpreted(tag, 6, same_steps);
        const uint64_t before = missed_sum();
        auto s = ready(tag, 6);
        there = parts;
        const bool good = s->run(kProgram) == kStopped && same_end(*s, *want) && s->ctx.image && s->ctx.image->function_count == uint32_t(__builtin_popcount(parts));
        const uint64_t missing = missed_sum() - before;
        bool entries = true;
        for (uint32_t p = 0; p < kParts; ++p) if (!(parts >> p & 1) && entered[p]) entries = false;                // a place without a function is not entered
        // Without a function all of it is interpreted; with all of them, nothing. Every place is come to, so each one takes something from the interpreter.
        const bool counted = parts == 0 ? missing == steps : parts == kAll ? missing == 0 : missing < steps && (missing > 0 || (parts & 1u << kStart));
        if (!good || !entries || !counted) { if (wrong++ < 5) std::printf("  FAIL parts 0x%03X: end %d, entries %d, %llu interpreted\n", parts, good, entries, static_cast<unsigned long long>(missing)); }
    }
    CHECK_EQ(wrong, 0);
}

// What is interpreted inside an image is counted to the instruction: here everything but `scramble`.
TEST_CASE(counts) {
    const uint32_t parts = 1u << kScramble;
    uint64_t steps = 0;
    interpreted(4, 8, steps);
    add("one function", program(4), functions(parts));
    const uint64_t before = missed_sum();
    auto s = ready(4, 8);
    there = parts;
    CHECK(s->run(kProgram) == kStopped);
    CHECK_EQ(entered[kScramble], 8);
    CHECK_EQ(missed_sum() - before, steps - 8 * 7);                     // seven instructions
    CHECK(missed_at(kProgram, 0x88) > 0);                               // it ends where the function begins
}

// ---- Calls that do not come back to where they came from.
namespace {
constexpr uint32_t kOdd = 0x14000;
int after_the_call = 0, inner_calls = 0;

// outer calls middle, middle calls inner, and inner goes back to outer when $5 is set, as a longjmp does.
Assembler odd() {
    Assembler a(kOdd);
    const Label middle = a.label(), inner = a.label();
    a.i(Op::il, 6, 0);
    a.to(Op::brsl, 10, middle);                                         // 0x14004: linked in $10
    a.i(Op::ai, 6, 6, 1);                                               // 0x14008
    a.stop(7);
    a.skip_to(kOdd + 0x20);
    a.bind(middle);                                                     // 0x14020
    a.call(inner);
    a.i(Op::ai, 6, 6, 100);                                             // 0x14024
    a.i(Op::bi, 10);
    a.skip_to(kOdd + 0x40);
    a.bind(inner);                                                      // 0x14040
    a.i(Op::brz, 5, 8);
    a.i(Op::bi, 10);
    a.stop(8);                                                          // 0x14048: a stop inside two calls
    a.i(Op::ai, 6, 6, 300);                                             // 0x1404C
    a.back();
    return a;
}
SPU_FUNC(inner) {
    if (ctx.pc == 0x1404C) goto at_1404C;
    ++inner_calls;
    if (!spu_is_zero(ctx.r[5])) SPU_GO(ctx.r[10].u32[3]);
    SPU_STOP(8, 0x1404C);
at_1404C:
    ctx.r[6] = spu_ai(ctx.r[6], 300);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(middle) {
    if (ctx.pc == 0x14024) goto at_14024;
    ctx.r[0] = spu_link(0x14024);
    ctx.pc = 0x14040;
    SPU_CALL(inner, 0x14024);
at_14024:
    ++after_the_call;
    ctx.r[6] = spu_ai(ctx.r[6], 100);
    SPU_GO(ctx.r[10].u32[3]);
}
SPU_FUNC(outer) {
    if (ctx.pc == 0x14008) goto at_14008;
    ctx.r[6] = spu_il(0);
    ctx.r[10] = spu_link(0x14008);
    ctx.pc = 0x14020;
    SPU_CALL(middle, 0x14008);
at_14008:
    ctx.r[6] = spu_ai(ctx.r[6], 1);
    SPU_STOP(7, 0x14010);
}
}  // namespace

TEST_CASE(calls_that_come_back_elsewhere) {
    const Assembler a = odd();
    add("odd", a, {{0x14000, outer}, {0x14008, outer}, {0x14020, middle}, {0x14024, middle}, {0x14040, inner}, {0x1404C, inner}});
    for (const uint32_t jumps : {1u, 0u}) {
        after_the_call = inner_calls = 0;
        auto s = make(a), want = make(a);
        s->ctx.r[5] = want->ctx.r[5] = spu_il(int32_t(jumps));
        const uint64_t before = missed_sum();
        if (jumps) {
            CHECK(s->run(kOdd) == kStopped);
            CHECK(want->interpret(kOdd) == kStopped);
            CHECK(s->word(6) == 1 && after_the_call == 0);              // the rest of `middle` was left out
        } else {
            CHECK(s->run(kOdd) == kStopped);                            // stands in `inner`, with every host call gone
            CHECK(s->ctx.pc == 0x1404C && s->word(6) == 0 && s->machine.stops == std::vector<uint32_t>{8});
            CHECK(s->run(s->ctx.pc) == kStopped);                       // and goes on there
            CHECK(want->interpret(kOdd) == kStopped && want->interpret(want->ctx.pc) == kStopped);
            CHECK(s->word(6) == 401 && after_the_call == 1);
        }
        CHECK(same_end(*s, *want));
        CHECK_EQ(inner_calls, 1);
        CHECK_EQ(s->ctx.pc, 0x14010u);
        CHECK_EQ(missed_sum(), before);
    }
    auto s = make(a);                                                   // a stop that the host answers: the program goes on behind it, through run()
    s->ctx.r[5] = spu_il(0);
    struct Ends final : SPUHost {
        std::vector<uint32_t> stops;
        uint32_t read(SPUContext&, uint32_t) override { return 0; }
        void write(SPUContext&, uint32_t, uint32_t) override {}
        uint32_t count(SPUContext&, uint32_t) override { return 0; }
        void stop(SPUContext& ctx, uint32_t code) override { stops.push_back(code); if (code == 7) ctx.leave = kEnded; }
        void halt(SPUContext&) override {}
        void illegal(SPUContext& ctx, uint32_t, uint32_t) override { ctx.leave = kEnded; }
    } host;
    s->ctx.host = &host;
    CHECK(s->run(kOdd) == kEnded);
    CHECK(host.stops == (std::vector<uint32_t>{8, 7}));
    CHECK_EQ(s->word(6), 401u);
}

// ctx.leave belongs to the host: who has ended a program before it runs, or does not take it back after a stop, has ended it.
TEST_CASE(leave_is_the_hosts) {
    auto s = make(program(5));
    s->machine.in = {3};
    s->ctx.pc = kProgram, s->ctx.leave = kEnded;
    CHECK(run(s->ctx) == kEnded);
    CHECK(s->ctx.pc == kProgram && s->machine.in.size() == 1);
    CHECK(s->run(kProgram + 2) == kStopped);                            // the lowest bits of an address do not count
    CHECK(run(s->ctx) == kStopped);
    CHECK_EQ(s->machine.stops.size(), size_t(1));
}

TEST_CASE(only_the_interpreter) {
    uint64_t steps = 0;
    const auto want = interpreted(6, 9, steps);
    add("not used", program(6), functions(kAll));
    const uint64_t before = missed_sum();
    set_interpreter_only(true);
    auto s = ready(6, 9);
    there = kAll;
    CHECK(s->run(kProgram) == kStopped);
    set_interpreter_only(false);
    CHECK(same_end(*s, *want));
    for (const int n : entered) CHECK_EQ(n, 0);
    CHECK(s->ctx.image == nullptr);
    CHECK_EQ(missed_sum(), before);                                     // by the test's own wish, so nothing is missing
    s = ready(6, 9);
    there = kAll;
    CHECK(s->run(kProgram) == kStopped);
    CHECK_EQ(entered[kStart], 1);
    CHECK(same_end(*s, *want));
}

TEST_CASE(a_new_program) {
    auto s = std::make_unique<Spu>();
    std::memset(&s->ctx, 0xAB, sizeof s->ctx);
    s->ls[0x123] = 7;
    reset(s->ctx, s->ls, s->machine, 0x7FE05);
    const SPURegister zero{};
    for (int r = 0; r < 128; ++r) if (r != 1) CHECK(std::memcmp(&s->ctx.r[r], &zero, sizeof zero) == 0);
    CHECK(s->word(1) == 0x3FFF0 && s->word(1, 1) == 0 && s->word(1, 2) == 0 && s->word(1, 3) == 0);
    CHECK(std::memcmp(&s->ctx.fpscr, &zero, sizeof zero) == 0);
    CHECK(s->ctx.pc == 0x3FE04 && s->ctx.srr0 == 0 && s->ctx.base == 0 && s->ctx.leave == kStay && s->ctx.interrupts == 0 && s->ctx.image_changed == 0);
    CHECK(s->ctx.image == nullptr && s->ctx.host == &s->machine && s->ctx.ls == s->ls && s->ctx.user == nullptr);
    CHECK_EQ(s->ls[0x123], uint8_t(7));                                 // the local store is the host's to fill
}

TEST_MAIN_BEGIN
RUN(the_program);
RUN(all_of_it);
RUN(none_of_it);
RUN(any_part_of_it);
RUN(counts);
RUN(calls_that_come_back_elsewhere);
RUN(leave_is_the_hosts);
RUN(only_the_interpreter);
RUN(a_new_program);
TEST_MAIN_END
