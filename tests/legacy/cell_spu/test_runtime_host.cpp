// run() and the machine around it: the floating point of the host's thread, several threads, a program that is ended from outside, interrupts between recompiled functions.
#include "test_runtime.hpp"

#include <atomic>
#include <chrono>
#include <thread>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

// ---- Floating point.
namespace {
#if defined(__x86_64__) || defined(_M_X64)
constexpr uint32_t kUp = 0x4000, kTrap = 0x0200, kTrapsOff = 0x1F80, kTrapsOn = 0;             // round up; the mask of division by zero; what the guard sets, what it clears
uint32_t with_traps(uint32_t mode) { return mode & ~kTrap; }
#else
constexpr uint32_t kUp = 0x00400000, kTrapsOff = 0, kTrapsOn = 0x9F00;
uint32_t with_traps(uint32_t mode) { return mode; }                     // most processors of 64-bit ARM have no traps, and their enable bits read as 0
#endif

uint32_t mode_in_function = 0, mode_in_host = 0;
Assembler adds() {
    Assembler a(0x4000);
    a.i(Op::wrch, MfcCmd, 3);
    a.i(Op::fa, 6, 3, 5);                                               // 0x4004
    a.stop(1);
    return a;
}
SPU_FUNC(adds_program) {
    mode_in_function = spu_host_mode();
    SPU_WRCH(MfcCmd, ctx.r[3].u32[3], 0x4004);
    ctx.r[6] = spu_fa(ctx.r[3], ctx.r[5]);                              // the fast form: wrong in any other state than the SPU's
    SPU_STOP(1, 0x400C);
}
}  // namespace

TEST_CASE(float_mode) {
    const uint32_t own = spu_host_mode();
    CHECK(!spu_host_mode_is_set());
    for (const uint32_t mode : {own, own | kUp, with_traps(own)}) {
        spu_host_mode_set(mode);
        const uint32_t before = spu_host_mode();                        // as the processor keeps it
        {
            const FloatMode outer;
            CHECK(spu_host_mode_is_set());
            CHECK((spu_host_mode() & kTrapsOff) == kTrapsOff && (spu_host_mode() & kTrapsOn) == 0);
            const uint32_t set = spu_host_mode();
            { const FloatMode inner; CHECK(spu_host_mode_is_set()); }
            CHECK_EQ(spu_host_mode(), set);
        }
        CHECK_EQ(spu_host_mode(), before);
    }
    spu_host_mode_set(own);
}

TEST_CASE(float_mode_of_run) {
    const Assembler a = adds();
    const uint32_t own = spu_host_mode();
    for (const uint32_t mode : {own, own | kUp}) {
        for (const bool known : {false, true}) {                        // interpreted first: the image is not registered yet
            if (known) {
                static const SPUImage& once = add("adds", a, {{0x4000, adds_program}});
                (void)once;
            }
            auto s = make(a);
            s->ctx.r[3] = spu_from(spu_all32(0x3F800000));              // 1, and a little more than half of the last bit of 1
            s->ctx.r[5] = spu_from(spu_all32(0x33FFFFFF));
            s->machine.transfer = [](SPUContext&, uint32_t) { mode_in_host = spu_host_mode(); };
            mode_in_function = mode_in_host = 0;
            spu_host_mode_set(mode);
            const uint32_t before = spu_host_mode();
            CHECK(s->run(0x4000) == kStopped);
            const uint32_t after = spu_host_mode();
            spu_host_mode_set(own);
            CHECK_EQ(after, before);
            CHECK_EQ(s->word(6), 0x3F800000u);                          // rounded to the nearest, or up, it would be 0x3F800001
            CHECK_EQ(mode_in_host & kSpuHostMode, kSpuHostMode);
            CHECK((mode_in_function & kSpuHostMode) == (known || mode != own ? kSpuHostMode : 0u));               // it ran when it was there
        }
    }
}

// ---- Threads: each its own program on the same images, while others are registered.
namespace {
std::atomic<int> outer_runs{0}, inner_runs{0};
constexpr int kTurns = 400;
Assembler work() {                                                      // $3 = $3 * 3 + 1, many times, the inner part in a second image that arrives each time
    Assembler a(0x5000);
    const Label loop = a.label();
    a.i(Op::il, 4, kTurns);
    a.bind(loop);
    a.i(Op::wrch, MfcCmd, 4);                                           // 0x5004
    a.i(Op::brasl, 0, 0x6000);
    a.i(Op::ai, 4, 4, -1);                                              // 0x500C
    a.to(Op::brnz, 4, loop);
    a.stop(2);
    return a;
}
Assembler inner_work(int32_t tag) {                                     // `tag` makes it a program of its own; nobody reads the register, and inner_program() leaves it out
    Assembler a(0x6000);
    a.i(Op::il, 6, tag);
    a.i(Op::shli, 5, 3, 1);
    a.i(Op::a, 3, 3, 5);
    a.i(Op::ai, 3, 3, 1);
    a.back();
    a.align(16);
    return a;
}
SPU_FUNC(work_program) {
    outer_runs.fetch_add(1, std::memory_order_relaxed);
    if (ctx.pc == 0x500C) goto at_500C;
    ctx.r[4] = spu_il(kTurns);
at_5004:
    SPU_WRCH(MfcCmd, ctx.r[4].u32[3], 0x5008);
    ctx.r[0] = spu_link(0x500C);
    SPU_GO(0x6000);
at_500C:
    ctx.r[4] = spu_ai(ctx.r[4], -1);
    if (spu_not_zero(ctx.r[4])) goto at_5004;
    SPU_STOP(2, 0x5018);
}
SPU_FUNC(inner_program) {
    inner_runs.fetch_add(1, std::memory_order_relaxed);
    ctx.r[5] = spu_shli(ctx.r[3], 1);
    ctx.r[3] = spu_a(ctx.r[3], ctx.r[5]);
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
}  // namespace

TEST_CASE(threads) {
    const Assembler a = work();
    add("work", a, {{0x5000, work_program}, {0x500C, work_program}});
    for (int32_t t = 0; t < 4; ++t) add("inner", inner_work(100 + t), {{0x6000, inner_program}});
    std::atomic<int> good{0};
    std::vector<std::thread> all;
    for (uint32_t t = 0; t < 4; ++t) {
        all.emplace_back([&a, &good, t] {
            auto s = make(a);
            const std::vector<uint8_t> known = inner_work(100 + int32_t(t)).bytes(), unknown = inner_work(200 + int32_t(t)).bytes();       // every eighth one has no translation
            s->machine.transfer = [&](SPUContext& ctx, uint32_t turn) {
                std::memcpy(ctx.ls + 0x6000, (turn % 8 ? known : unknown).data(), known.size());
                code_written(ctx, 0x6000, uint32_t(known.size()));
            };
            s->ctx.r[3] = spu_from(spu_all32(t));
            uint32_t want = t;
            for (int n = 0; n < kTurns; ++n) want = want * 3 + 1;
            const bool stopped = s->run(0x5000) == kStopped;
            if (stopped && s->word(3) == want) ++good;
        });
    }
    for (int32_t n = 0; n < 200; ++n) add("another", inner_work(1000 + n), {{0x6000, inner_program}});
    for (std::thread& t : all) t.join();
    CHECK_EQ(good.load(), 4);
    CHECK_EQ(inner_runs.load(), 4 * (kTurns - kTurns / 8));
    CHECK_EQ(outer_runs.load(), 4 * (kTurns + 1));
}

// ---- A program that never stops, ended by another thread: in recompiled code that comes back to run(), and in the interpreter.
namespace {
std::atomic<int> turns{0};
SPU_FUNC(for_ever) {
    turns.fetch_add(1, std::memory_order_relaxed);
    SPU_GO(0x7000);
}
struct Counts final : SPUHost {
    uint32_t read(SPUContext&, uint32_t) override { return 0; }
    void write(SPUContext&, uint32_t, uint32_t) override {}
    uint32_t count(SPUContext&, uint32_t) override { turns.fetch_add(1, std::memory_order_relaxed); return 0; }
    void stop(SPUContext& ctx, uint32_t) override { ctx.leave = kStopped; }
    void halt(SPUContext& ctx) override { ctx.leave = kHalted; }
    void illegal(SPUContext& ctx, uint32_t, uint32_t) override { ctx.leave = kHalted; }
};
}  // namespace

TEST_CASE(ended_from_outside) {
    Assembler known(0x7000), unknown(0x7100);
    known.i(Op::br, 0);
    known.align(16);
    unknown.i(Op::rchcnt, 5, RdInMbox);
    unknown.i(Op::br, -4);
    add("for ever", known, {{0x7000, for_ever}});
    for (const uint32_t from : {0x7000u, 0x7100u}) {
        auto s = make(known);
        unknown.place(s->ls);
        Counts host;
        s->ctx.host = &host;
        s->ctx.pc = from;
        turns = 0;
        std::atomic<int> result{-1};
        std::thread runs([&] { result = int(run(s->ctx)); });
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (turns < 10000 && std::chrono::steady_clock::now() < limit) std::this_thread::yield();
        __atomic_store_n(&s->ctx.leave, uint32_t(kEnded), __ATOMIC_RELEASE);
        runs.join();
        CHECK(turns >= 10000);
        CHECK_EQ(result.load(), int(kEnded));
    }
}

// ---- An event that waits is taken between two functions. The handler at address 0 has no translation, and goes back to where the program was.
namespace {
int slices = 0;
Assembler interruptible() {
    Assembler a(0x8000);
    const Label loop = a.label();
    a.i(Op::il, 4, 100);
    a.bind(loop);
    a.i(Op::ai, 4, 4, -1);                                              // 0x8004
    a.to(Op::brnz, 4, loop);
    a.stop(3);
    return a;
}
SPU_FUNC(interruptible_program) {
    if (ctx.pc == 0x8004) goto at_8004;
    ctx.r[4] = spu_il(100);
at_8004:
    ++slices;
    ctx.r[4] = spu_ai(ctx.r[4], -1);
    if (slices == 40) static_cast<Machine*>(ctx.host)->waiting = true;
    if (spu_not_zero(ctx.r[4])) SPU_GO(0x8004);
    SPU_STOP(3, 0x8010);
}
}  // namespace

TEST_CASE(interrupts) {
    Assembler handler(0);
    handler.i(Op::ai, 20, 20, 1);
    handler.i(Op::rdch, 21, RdSRR0);
    handler.i(Op::rdch, 22, RdMachStat);
    handler.i(Op::ori, 23, 4, 0);
    handler.i(Op::wrch, WrEventAck, 3);
    handler.enabling(Op::iret);
    const Assembler a = interruptible();
    add("interruptible", a, {{0x8000, interruptible_program}, {0x8004, interruptible_program}});
    for (const bool allowed : {true, false}) {
        slices = 0;
        auto s = make(a);
        handler.place(s->ls);
        s->ctx.interrupts = allowed;
        CHECK(s->run(0x8000) == kStopped);
        CHECK(slices == 100 && s->word(4) == 0);
        CHECK_EQ(s->word(20), uint32_t(allowed));                       // once, for it was acknowledged
        CHECK_EQ(s->machine.waiting, !allowed);
        CHECK_EQ(s->ctx.interrupts, uint32_t(allowed));
        if (allowed) CHECK(s->word(21) == 0x8004 && s->word(22) == 0 && s->word(23) == 60);     // where, with interrupts off, and right behind the function that made the event
    }
}

TEST_MAIN_BEGIN
RUN(float_mode);
RUN(float_mode_of_run);
RUN(threads);
RUN(ended_from_outside);
RUN(interrupts);
TEST_MAIN_END
