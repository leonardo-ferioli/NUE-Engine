// The contract between generated code, the function table and the bridge, on code written by hand exactly as nue_sh_recomp has to write it (include/nue_legacy/sh/recomp.h). test_contract_sh2.cpp and
// test_contract_sh4.cpp define SH_PROFILE and SH_MEMORY, include recomp.h and then this file, so both processors run the same guest: calls, calls through a register, returns that skip a level, a task switch,
// checkpoints, two processors in turns, interrupts, `rte` to another task, services of the host.
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/sh/abi.hpp"
#include "nue_legacy/sh/catalogue.hpp"
#include "nue_test.h"

#include <vector>

using nue::legacy::machine::Clock;
using nue::legacy::machine::Event;

struct Env { using Memory = SH_MEMORY; static constexpr Profile profile = SH_PROFILE; static constexpr Convention convention = Convention::hitachi; };

// ---------------------------------------------------------------------------------------------------- the "generated" code
SH_DECLARE(sub_1000)
SH_DECLARE(sub_100E)
SH_DECLARE(sub_1012)
SH_DECLARE(sub_1100)
SH_DECLARE(sub_1200)
SH_DECLARE(sub_1300)
SH_DECLARE(sub_1400)
SH_DECLARE(sub_1500)
SH_DECLARE(sub_1600)

// int sum(const int* p, int n)
SH_FUNC(sub_1000) {
    SH_ENTER(0x1000)
    ctx.r[0] = 0u;                                                 // 1000: mov #0,r0
loc_1002:
    ctx.r[1] = SH_LOAD_U32(ctx.r[4]); ctx.r[4] += 4u;              // 1002: mov.l @r4+,r1
    ctx.r[5] -= 1u; ctx.t = ctx.r[5] == 0u;                        // 1004: dt r5
    {                                                              // 1006: bf/s 1002 ; add r1,r0
        const uint32_t t = ctx.t;
        ctx.r[0] += ctx.r[1];
        if (!t) { SH_CHECKPOINT(0x1002, 4) goto loc_1002; }
    }
    { const uint32_t target = ctx.pr; SH_RETURN(target) }          // 100A: rts ; nop
    SH_RESUME_BEGIN SH_RESUME_CASE(1002) SH_RESUME_END
}

// int twice(int v)
SH_FUNC(sub_100E) {
    SH_ENTER(0x100E)
    { const uint32_t target = ctx.pr; ctx.r[4] += ctx.r[4]; SH_RETURN(target) }                          // 100E: rts ; add r4,r4
    SH_RESUME_BEGIN SH_RESUME_END
}

// int calls(int v) { twice(v), v + 0 }: the slot changes the register that the call has read already
SH_FUNC(sub_1012) {
    SH_ENTER(0x1012)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;         // 1012: sts.l pr,@-r15
    ctx.r[1] = 0x100Eu;                                            // 1014: mov.l 0x1024,r1
    {                                                              // 1016: jsr @r1 ; mov #0,r1
        const uint32_t target = ctx.r[1];
        ctx.pr = 0x101Au;
        ctx.r[1] = 0u;
        SH_CALL_EXPECTED(sub_100E, 0x100E, target, 0x101A)
    }
loc_101A:
    ctx.r[0] = ctx.r[4];                                           // 101A: mov r4,r0
    ctx.r[0] += ctx.r[1];                                          // 101C: add r1,r0
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;              // 101E: lds.l @r15+,pr
    { const uint32_t target = ctx.pr; SH_RETURN(target) }          // 1020: rts ; nop
    SH_RESUME_BEGIN SH_RESUME_CASE(101A) SH_RESUME_END
}

// int f(int v, int (*g)(int)) { return g(v) + 1; }
SH_FUNC(sub_1100) {
    SH_ENTER(0x1100)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    { const uint32_t target = ctx.r[5]; ctx.pr = 0x1106u; SH_CALL_INDIRECT(target, 0x1106) }
loc_1106:
    ctx.r[0] += 1u;
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(1106) SH_RESUME_END
}

// Takes the return address of its caller's caller from the stack and goes there, as a function that skips a level does.
SH_FUNC(sub_1200) {
    SH_ENTER(0x1200)
    ctx.r[0] = 100u;
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// if (n == 0) return; --n; goes on at itself by a jump: a program that calls nothing
SH_FUNC(sub_1300) {
    SH_ENTER(0x1300)
    if (ctx.r[4] == 0u) { const uint32_t target = ctx.pr; SH_RETURN(target) }
    ctx.r[4] -= 1u;
    ctx.r[0] += 1u;
    SH_TAIL_CALL(sub_1300, 0x1300)
    SH_RESUME_BEGIN SH_RESUME_END
}

// void switch_task(Task* from, Task* to): r8 and pr and r15 in a block each. The other task goes on where it called this.
SH_FUNC(sub_1400) {
    SH_ENTER(0x1400)
    SH_STORE_U32(ctx.r[4], ctx.r[15]);
    SH_STORE_U32(ctx.r[4] + 4u, ctx.pr);
    SH_STORE_U32(ctx.r[4] + 8u, ctx.r[8]);
    ctx.r[15] = SH_LOAD_U32(ctx.r[5]);
    ctx.pr = SH_LOAD_U32(ctx.r[5] + 4u);
    ctx.r[8] = SH_LOAD_U32(ctx.r[5] + 8u);
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// A task: adds r8 to the word at 0x3000 three times, giving the processor to the other task after each; r8 and r9 say who it is and who the other one is.
SH_FUNC(sub_1500) {
    SH_ENTER(0x1500)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    SH_STORE_U32(ctx.r[8] + 12u, 3u);
loc_1508:
    SH_STORE_U32(0x3000u, SH_LOAD_U32(0x3000u) * 10u + (ctx.r[8] >> 8 & 15u));
    ctx.r[4] = ctx.r[8];
    ctx.r[5] = ctx.r[8] ^ 0x300u;                                  // the blocks are at 0x3100 and 0x3200
    { ctx.pr = 0x1514u; SH_CALL(sub_1400, 0x1400, 0x1514) }
loc_1514:
    {
        const uint32_t left = SH_LOAD_U32(ctx.r[8] + 12u) - 1u;
        SH_STORE_U32(ctx.r[8] + 12u, left);
        if (left != 0u) goto loc_1508;
    }
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(1508) SH_RESUME_CASE(1514) SH_RESUME_END
}

// The interrupt handler: ++*(int*)0x3004; rte. It changes r1, which on the SH-4 is the other bank's; on the SH-2 it saves it.
SH_FUNC(sub_1600) {
    SH_ENTER(0x1600)
    if (SH_PROFILE == Profile::sh2) { SH_STORE_U32(ctx.r[15] - 4u, ctx.r[1]); ctx.r[15] -= 4u; }
    ctx.r[1] = SH_LOAD_U32(0x3004u);
    ctx.r[1] += 1u;
    SH_STORE_U32(0x3004u, ctx.r[1]);
    if (SH_PROFILE == Profile::sh2) { ctx.r[1] = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u; }
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

static const CodeEntry kEntries[] = {{0x000, 0x0E, sub_1000}, {0x00E, 0x04, sub_100E}, {0x012, 0x12, sub_1012}, {0x100, 0x10, sub_1100}, {0x200, 0x08, sub_1200},
                                     {0x300, 0x0C, sub_1300}, {0x400, 0x14, sub_1400}, {0x500, 0x28, sub_1500}, {0x600, 0x14, sub_1600}};
static const CodeSection kSection = {"main", 0x1000, 0x620, nullptr, 0, 0, 0, kEntries, 9, true};
static const CodeModule kModule = {kCodeModuleVersion, SH_PROFILE, "contract", 0x1000, &kSection, 1};

// ---------------------------------------------------------------------------------------------------- the machine
class TestHost final : public Host {
public:
    TestHost() { table.add(kSection); }
    FunctionTable table{SH_MEMORY::code_mask};
    Clock clock;
    unsigned checkpoints = 0, calls_to_nowhere = 0;
    Interrupt waiting;                                             // one interrupt line
    uint64_t slice = 0;                                            // two processors: how long each runs before it is parked

    void prepare(Context& ctx) { table.attach(ctx); ctx.host = this; clock.follow(&ctx.cycles, &ctx.yield_at); ctx.r[15] = 0x8000; clock.service(); }

    void run(Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override {
        if (table.enter(ctx, base)) return;                        // a label inside a function
        ++calls_to_nowhere;
        ctx.pc = ctx.pr;
    }
    void checkpoint(Context& ctx, uint8_t* base) override {
        ++checkpoints;
        if (slice) { ctx.yield_at = ctx.cycles + slice; park(ctx); return; }
        for (;;) {
            clock.service();
            if (!waiting.level || !accepts<SH_PROFILE>(ctx, waiting)) return;
            const uint32_t back = ctx.pc;
            const Interrupt i = waiting;
            waiting = {};
            enter_interrupt<SH_PROFILE, SH_MEMORY>(ctx, base, i);
            enter_guest(ctx);
            table.once(ctx, base);
            leave_guest(ctx);
            if (ctx.pc != back) return;
        }
    }
    void sleep(Context& ctx, uint8_t* base) override { clock.skip(); checkpoint(ctx, base); }
    void trapa(Context& ctx, uint8_t* base, uint32_t, unsigned number) override { enter_trap<SH_PROFILE, SH_MEMORY>(ctx, base, number); }
    uint64_t read(Context&, uint32_t, unsigned) override { return 0; }
    void write(Context&, uint32_t, uint64_t, unsigned) override {}
};

struct Guest {
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x10000);
    TestHost host;
    Context ctx;
    Guest() { host.prepare(ctx); }
    uint8_t* base() { return memory.data(); }
    uint32_t word(uint32_t at) { return load_memory<SH_MEMORY, uint32_t>(base(), at); }
    void word(uint32_t at, uint32_t v) { store_memory<SH_MEMORY, uint32_t>(base(), at, v); }
    template <class R = void, class... A> R call(uint32_t address, A... a) { return call_guest<Env, R>(ctx, base(), address, a...); }
};

TEST_CASE(calls) {
    Guest g;
    const uint32_t values[] = {1, 0x100, 0x12340000, 0xFFFFFFFF, 41};
    for (unsigned i = 0; i < 5; ++i) g.word(0x2000 + 4 * i, values[i]);
    CHECK_EQ((g.call<uint32_t>(0x1000, 0x2000u, 5)), 0x12340129u);
    CHECK_EQ(g.ctx.r[4], 0x2014u);
    CHECK_EQ((g.call<int>(0x1012, 7)), 14);
    CHECK_EQ(g.ctx.r[15], 0x8000u);
    CHECK_EQ((g.call<int>(0x1100, 20, 0x1012u)), 41);
    CHECK_EQ((g.call<int>(0x1100, 20, 0x5550u)), 42);              // through a pointer to nowhere: the host is asked, and r0 is still what the call before left there
    CHECK_EQ(g.host.calls_to_nowhere, 1u);
}

TEST_CASE(a_return_that_skips_a_level) {
    Guest g;
    // sub_1100 calls sub_1100, which calls sub_1200, which drops the inner one: only one of the two additions happens.
    g.ctx.r[6] = 0;
    g.word(0x7FFC, 0);
    CHECK_EQ((g.call<int>(0x1100, 0, 0x1200u)), 100);              // sub_1200 took the word that sub_1100 had pushed: kHostReturn. Nothing after the call ran
    CHECK_EQ(g.ctx.r[15], 0x8000u);
}

TEST_CASE(jumps_do_not_pile_up) {
    Guest g;
    g.ctx.r[0] = 0;
    CHECK_EQ((g.call<int>(0x1300, 3000000)), 3000000);             // as host calls they would need some hundred megabytes of stack
}

TEST_CASE(entered_in_the_middle) {
    Guest g;
    g.ctx.r[15] = 0x7000;
    g.word(0x7000, kHostReturn);
    g.ctx.r[4] = 5;
    g.ctx.r[1] = 1;
    g.ctx.pc = 0x101A;                                             // nobody is inside sub_1012: the table finds it and enters it there
    g.host.run(g.ctx, g.base(), kHostReturn);
    CHECK_EQ(g.ctx.r[0], 6u);
    CHECK_EQ(g.ctx.r[15], 0x7004u);
    CHECK(g.host.table.containing(0x101C) != nullptr);
    CHECK(g.host.table.containing(0x1080) == nullptr);
    g.ctx.pr = kHostReturn;
    g.ctx.pc = 0x101C;                                             // inside, and not a label
    g.host.run(g.ctx, g.base(), kHostReturn);
    CHECK_EQ(g.host.calls_to_nowhere, 1u);
}

TEST_CASE(tasks_of_the_game) {
    Guest g;
    // Two tasks that hand over to each other through a routine of the game that changes stacks. No host stack for either, and nobody told the machine which routine it is.
    g.word(0x3000, 0);
    g.word(0x3200, 0x6000 - 4);                                    // task 2 begins as if it had called switch_task: on its stack, at the label after the call, with one turn done
    g.word(0x3204, 0x1508);
    g.word(0x3208, 0x3200);
    g.word(0x320C, 3);
    g.word(0x6000 - 4, 0x5550);
    g.ctx.r[8] = 0x3100;
    g.call(0x1500);
    CHECK_EQ(g.word(0x3000), 121212u);
    CHECK_EQ(g.ctx.r[8], 0x3100u);
}

TEST_CASE(time) {
    Guest g;
    unsigned ticks = 0;
    Event tick([&](uint64_t when) { ++ticks; g.host.clock.at(tick, when + 100); });
    g.host.clock.at(tick, 100);
    CHECK_EQ((g.call<int>(0x1000, 0x2000u, 251)), 0);
    CHECK_EQ(g.ctx.cycles, uint64_t(1000));                        // 250 turns of 4
    CHECK_EQ(ticks, 10u);
    CHECK_EQ(g.host.checkpoints, 10u);
    g.host.clock.cancel(tick);
    g.host.clock.service();
    g.host.checkpoints = 0;
    g.host.clock.attention();
    g.call(0x1000, 0x2000u, 10);
    CHECK_EQ(g.host.checkpoints, 1u);
}

TEST_CASE(interrupts) {
    Guest g;
    g.ctx.sr = 0;
    g.ctx.vbr = SH_PROFILE == Profile::sh4 ? 0x1600 - kVectorInterrupt : 0x4000;
    g.word(0x4000 + 4 * 64, 0x1600);
    g.word(0x3004, 0);
    unsigned raised = 0;
    Event line([&](uint64_t when) { g.host.waiting = {8, 64, 0}; if (++raised < 3) g.host.clock.at(line, when + 100); });
    g.host.clock.at(line, 50);
    for (unsigned i = 0; i < 200; ++i) g.word(0x2000 + 4 * i, i);
    g.ctx.r[1] = 0;
    CHECK_EQ((g.call<uint32_t>(0x1000, 0x2000u, 200)), 19900u);    // the loop did not notice
    CHECK_EQ(g.word(0x3004), 3u);
    CHECK_EQ(g.ctx.r[15], 0x8000u);
    CHECK_EQ(ops::status::read_sr(g.ctx) & ~kSrT, 0u);             // mask, bank and blocking are back
    // An `rte` that the program does by itself opens the mask as well: the next checkpoint comes at once, whatever the clock had said.
    g.ctx.yield_at = ~uint64_t(0);
    g.ctx.spc = 0x1234;
    g.word(0x8000, 0x1234);
    g.word(0x8004, 0);
    CHECK_EQ((leave_exception<SH_PROFILE, SH_MEMORY>(g.ctx, g.base())), 0x1234u);
    CHECK_EQ(g.ctx.yield_at, uint64_t(0));
    g.ctx.r[15] = 0x8000;
    // Masked: it waits.
    g.host.waiting = {8, 64, 0};
    g.ctx.sr = 8u << 4;
    g.host.clock.attention();
    g.call(0x1000, 0x2000u, 10);
    CHECK_EQ(g.word(0x3004), 3u);
    g.ctx.sr = 7u << 4;
    g.host.clock.attention();
    g.call(0x1000, 0x2000u, 10);
    CHECK_EQ(g.word(0x3004), 4u);
}

TEST_CASE(a_handler_that_returns_somewhere_else) {
    Guest g;
    // The interrupt arrives in sum(); what the handler goes back to was replaced by the program (its scheduler does that): the loop is never finished, twice() runs instead.
    g.ctx.sr = 0;
    g.ctx.vbr = SH_PROFILE == Profile::sh4 ? 0x1600 - kVectorInterrupt : 0x4000;
    struct Swap final : Host {
        TestHost* host;
        void run(Context& c, uint8_t* b, uint32_t u) override { host->run(c, b, u); }
        void missing(Context& c, uint8_t* b) override { host->missing(c, b); }
        void sleep(Context&, uint8_t*) override {}
        uint64_t read(Context&, uint32_t, unsigned) override { return 0; }
        void write(Context&, uint32_t, uint64_t, unsigned) override {}
        void checkpoint(Context& c, uint8_t* b) override {
            host->clock.service();
            enter_interrupt<SH_PROFILE, SH_MEMORY>(c, b, {8, 64, 0});
            if (SH_PROFILE == Profile::sh4) c.spc = 0x100E; else store_memory<SH_MEMORY, uint32_t>(b, c.r[15], 0x100E);
            host->table.once(c, b);
        }
    } swap;
    swap.host = &g.host;
    g.word(0x4000 + 4 * 64, 0x1600);
    g.ctx.host = &swap;
    g.host.clock.attention();
    g.ctx.r[4] = 0;
    g.call(0x1000, 0x2000u, 200);
    CHECK_EQ(g.ctx.r[4], 2 * 0x2004u);
}

TEST_CASE(two_processors_in_turns) {
    // The same code on two contexts, parked and taken up again wherever they are. Neither has a host stack of its own.
    Guest g;
    Context other;
    g.host.prepare(other);
    other.r[15] = 0x7000;
    other.cpu = 1;
    for (unsigned i = 0; i < 100; ++i) { g.word(0x2000 + 4 * i, 1); g.word(0x2400 + 4 * i, 2); }
    Context* both[2] = {&g.ctx, &other};
    for (Context* c : both) {
        c->r[4] = c == &other ? 0x2400 : 0x2000;
        c->r[5] = 100;
        c->pr = kHostReturn;
        c->pc = 0x1000;
    }
    g.host.slice = 40;
    g.ctx.yield_at = other.yield_at = 40;
    unsigned turns = 0;
    while (both[0]->pc != kHostReturn || both[1]->pc != kHostReturn) {
        for (Context* c : both) { unpark(*c); g.host.run(*c, g.base(), kHostReturn); }
        if (++turns > 100) break;
    }
    CHECK(turns >= 10 && turns <= 12);
    CHECK_EQ(g.ctx.r[0], 100u);
    CHECK_EQ(other.r[0], 200u);
}

static int64_t mixed(Context& ctx, int32_t a, uint64_t b, const char* text, uint8_t last, bool flag, int32_t sixth) {
    return int64_t(a) + int64_t(b) + int64_t(text[0]) + last + int64_t(flag) + sixth + int64_t(ctx.r[8]);
}
static double floats(float a, double b, float c, float d, int32_t e) { return double(a) * 1000 + b * 100 + double(c) * 10 + double(d) + e; }
static Jump away(Context& ctx, uint32_t where) { ctx.pc = where; return {}; }

TEST_CASE(services_of_the_host) {
    Guest g;
    g.host.table.set(0x9000, &guest_function<Env, &mixed>);
    g.host.table.set(0x9002, &guest_function<Env, &floats>);
    g.host.table.set(0x9004, &guest_function<Env, &away>);
    g.memory[0x3000] = 'A';
    g.ctx.r[8] = 1000;
    const int64_t r = g.call<int64_t>(0x9000, -5, uint64_t(1) << 32, 0x3000u, uint8_t(7), true, -100);
    CHECK(r == (int64_t(1) << 32) - 5 + 65 + 7 + 1 - 100 + 1000);
    CHECK((g.call<double>(0x9002, 1.0f, 2.0, 3.0f, 4.0f, 5)) == 1239.0);
    if (SH_PROFILE == Profile::sh4) CHECK_EQ(g.ctx.fr[5], 0x40400000u);          // a in fr4, b in dr6, and c in the hole between them
    g.call(0x9004, kHostReturn);
}

TEST_CASE(programs_that_take_each_others_place) {
    static const CodeEntry one[] = {{0, 4, sub_100E}}, two[] = {{0, 4, sub_1200}};
    const uint8_t bytes_one[8] = {1, 2, 3, 4, 5, 6, 7, 8}, bytes_two[8] = {8, 7, 6, 5, 4, 3, 2, 1};
    static const CodeRange code[] = {{0, 4}, {6, 2}};              // bytes 4 and 5 of the first program are data
    const uint64_t hash_one = code_hash(bytes_one, 8, code, 2), hash_two = code_hash(bytes_two, 8);
    const CodeSection sections[2] = {{"one", 0x5000, 8, code, 2, hash_one, hash_one, one, 1, false}, {"two", 0x5000, 8, nullptr, 0, hash_two, hash_two, two, 1, false}};
    const CodeModule module = {kCodeModuleVersion, SH_PROFILE, "overlays", 0, sections, 2};
    Guest g;
    CodeCatalogue catalogue(g.host.table, [&](uint32_t address, uint32_t bytes) { return uint64_t(address) + bytes <= g.memory.size() ? g.base() + address : nullptr; });
    catalogue.add(module);
    catalogue.add(kModule);
    CHECK(!catalogue.arrive(0x5000));
    std::memcpy(g.base() + 0x5000, bytes_one, 8);
    CHECK_EQ(catalogue.changed(0x5000, 8), 1u);
    CHECK(g.host.table.find(0x5000) == sub_100E);
    g.memory[0x5005] = 99;                                         // it changes its data, and is still the same program after the next purge
    CHECK_EQ(catalogue.changed(0x5000, 8), 0u);
    CHECK(g.host.table.find(0x5000) == sub_100E);
    catalogue.changed(0x1000, 0x1000);                             // the resident program is not looked at
    CHECK(g.host.table.find(0x1000) == sub_1000);
    CHECK_EQ(catalogue.changed(0x5002, 2), 0u);
    std::memcpy(g.base() + 0x5000, bytes_two, 8);
    CHECK_EQ(catalogue.changed(0x5000, 8), 1u);
    CHECK(g.host.table.find(0x5000) == sub_1200);
    CHECK(g.host.table.find(0x1000) == sub_1000);
    g.memory[0x5000] = 0;
    CHECK_EQ(catalogue.changed(0x4FF0, 0x20), 0u);
    CHECK(g.host.table.find(0x5000) == nullptr);
    g.memory[0x5000] = 8;
    CHECK(catalogue.arrive(0x5000));
    CHECK(g.host.table.find(0x5000) == sub_1200);
}

TEST_CASE(a_short_program_over_a_long_one) {
    static const CodeEntry a[] = {{0, 4, sub_100E}}, b[] = {{0, 4, sub_1200}, {8, 4, sub_1300}};
    const uint8_t bytes_a[8] = {1, 2, 3, 4, 5, 6, 7, 8}, bytes_b[16] = {16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    const uint64_t hash_a = code_hash(bytes_a, 8), hash_b = code_hash(bytes_b, 16);
    const CodeSection sections[2] = {{"short", 0x5000, 8, nullptr, 0, hash_a, hash_a, a, 1, false}, {"long", 0x5000, 16, nullptr, 0, hash_b, hash_b, b, 2, false}};
    const CodeModule module = {kCodeModuleVersion, SH_PROFILE, "lengths", 0, sections, 2};
    Guest g;
    CodeCatalogue catalogue(g.host.table, [&](uint32_t address, uint32_t bytes) { return uint64_t(address) + bytes <= g.memory.size() ? g.base() + address : nullptr; });
    catalogue.add(module);
    std::memcpy(g.base() + 0x5000, bytes_b, 16);
    CHECK_EQ(catalogue.changed(0x5000, 16), 1u);
    CHECK(g.host.table.find(0x5008) == sub_1300);
    std::memcpy(g.base() + 0x5000, bytes_a, 8);
    CHECK_EQ(catalogue.changed(0x5000, 8), 1u);
    CHECK(g.host.table.find(0x5000) == sub_100E);
    CHECK(g.host.table.find(0x5008) == nullptr);                   // the rest of the long program is no program
}

TEST_MAIN_BEGIN
RUN(calls);
RUN(a_return_that_skips_a_level);
RUN(jumps_do_not_pile_up);
RUN(entered_in_the_middle);
RUN(tasks_of_the_game);
RUN(time);
RUN(interrupts);
RUN(a_handler_that_returns_somewhere_else);
RUN(two_processors_in_turns);
RUN(services_of_the_host);
RUN(programs_that_take_each_others_place);
RUN(a_short_program_over_a_long_one);
TEST_MAIN_END
