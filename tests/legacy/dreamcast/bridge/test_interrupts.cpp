// Interrupts as the processor takes them: by level and mask, blocked, one inside another, and handlers that do not come back to where the program was.
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

using Taken = Controller::Taken;

TEST_CASE(by_level_and_mask) {
    Console c;
    c.add(kTurnsProgram);
    c.add(kQuickHandler);
    c.open(8);
    c->raise(8);
    c->raise(5);
    CHECK(c->run_until(100));
    CHECK(c.lines.taken.empty());                                  // the mask is 8: only a higher level comes through
    c->raise(9);
    c->raise(12);
    CHECK(c->run_until(200));
    CHECK_EQ(c.lines.taken.size(), size_t(2));
    CHECK((c.lines.taken[0] == Taken{12, 100}));                   // the most urgent first; both before the program goes on
    CHECK((c.lines.taken[1] == Taken{9, 120}));
    CHECK_EQ(c.word(kHandled), 2u);
    CHECK_EQ(c.ctx().sr, kSrMd | 8u << 4);                         // the handler's status register is gone
    c.open(4);
    CHECK(c->run_until(300));
    CHECK_EQ(c.lines.taken.size(), size_t(4));
    CHECK_EQ(c.lines.taken[2].line, 8u);
    CHECK_EQ(c.lines.taken[3].line, 5u);
    c.open(15);
    c->raise(15);
    c->raise(16);                                                  // cannot be masked
    CHECK(c->run_until(400));
    CHECK_EQ(c.lines.taken.size(), size_t(5));
    CHECK_EQ(c.lines.taken[4].line, 16u);
}

// 20 turns with interrupts blocked, then `ldc` opens them, and it is there that a waiting one is taken.
SH_FUNC(sub_8C012100) {
    SH_ENTER(0x8C012100)
    SH_CHECKPOINT(0x8C012100, 0)
    ctx.r[8] = 20u;
loc_8C012102:
    ctx.r[8] -= 1u;
    if (ctx.r[8] != 0u) { SH_CHECKPOINT(0x8C012102, 10) goto loc_8C012102; }
    SH_WRITE_SR(kSrMd);
    ctx.cycles += 14u;
    SH_SR_WRITTEN(0x8C01210A)
loc_8C01210A:
    SH_STORE_U32(kSeen, SH_LOAD_U32(kHandled));
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012102) SH_RESUME_CASE(8C01210A) SH_RESUME_END
}
static const CodeEntry kOpensEntries[] = {{0, 0x20, sub_8C012100}};
static const CodeSection kOpens = {"opens", 0x8C012100, 0x20, nullptr, 0, 0, 0, kOpensEntries, 1, true};

TEST_CASE(blocked) {
    Console c;
    c.add(kOpens);
    c.add(kQuickHandler);
    Alarm alarm(c->clock(), [&](uint64_t) { c->raise(15); });
    alarm.at(55);
    c->start(0x8C012100);                                          // a program begins with SR.BL set and the mask at 15
    CHECK_EQ(c.ctx().sr, kSrMd | kSrBl | kSrMask);
    CHECK(!c->run_until(1000));                                    // it returned: over
    CHECK_EQ(c.lines.taken.size(), size_t(1));
    CHECK((c.lines.taken[0] == Taken{15, 204}));
    CHECK_EQ(c.word(kSeen), 1u);                                   // before the instruction after it
    CHECK_EQ(c.ctx().cycles, uint64_t(227));
    CHECK_EQ(c.ctx().pc, kHostReturn);
}

TEST_CASE(one_inside_another) {
    Console c;
    c.add(kTurnsProgram);
    c.add(kPatientHandler);
    c.open();
    Alarm first(c->clock(), [&](uint64_t) { c->raise(8); });
    Alarm others(c->clock(), [&](uint64_t) { c->raise(12); c->raise(5); });
    first.at(105);
    others.at(145);
    CHECK(c->run_until(2000));
    // 8 at the end of the turn; 12 in the middle of its handler; 5 has to wait for both.
    CHECK_EQ(c.lines.taken.size(), size_t(3));
    CHECK((c.lines.taken[0] == Taken{8, 110}));
    CHECK((c.lines.taken[1] == Taken{12, 150}));
    CHECK((c.lines.taken[2] == Taken{5, 330}));                    // 110 cycles for each handler: 10, nine turns of 10, 10
    CHECK_EQ(c.word(kDeepest), 2u);
    CHECK_EQ(c.word(kDepth), 0u);
    CHECK_EQ(c.word(kHandled), 3u);
    CHECK_EQ(c.ctx().r[15], kStackTop);
    CHECK_EQ(c.ctx().sr, kSrMd);
    CHECK_EQ(c.word(kTurns), 11u + (2000 - 440) / 10);
}

// Two tasks that never return, and a handler that changes them: it keeps where each was, its r8 and its stack.
SH_FUNC(sub_8C012200) {
    SH_ENTER(0x8C012200)
loc_8C012202:
    SH_STORE_U32(ctx.r[8], SH_LOAD_U32(ctx.r[8]) + 1u);
    SH_CHECKPOINT(0x8C012202, 10)
    goto loc_8C012202;
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012202) SH_RESUME_END
}
SH_FUNC(sub_8C012240) {
    SH_ENTER(0x8C012240)
loc_8C012242:
    SH_STORE_U32(ctx.r[8], SH_LOAD_U32(ctx.r[8]) + 1u);
    SH_CHECKPOINT(0x8C012242, 10)
    goto loc_8C012242;
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012242) SH_RESUME_END
}
constexpr uint32_t kCurrent = 0x8C020100, kTasks = 0x8C020200;     // a block of 16 bytes for each: address, status register, r8, stack
SH_FUNC(changing_handler) {
    SH_ENTER(0x8C00FA00)
    ctx.r[0] = SH_LOAD_U32(kCurrent);
    ctx.r[1] = kTasks + 16u * ctx.r[0];
    SH_STORE_U32(ctx.r[1], ctx.spc);
    SH_STORE_U32(ctx.r[1] + 4u, ctx.ssr);
    SH_STORE_U32(ctx.r[1] + 8u, ctx.r[8]);
    SH_STORE_U32(ctx.r[1] + 12u, ctx.r[15]);
    ctx.r[0] ^= 1u;
    SH_STORE_U32(kCurrent, ctx.r[0]);
    ctx.r[1] = kTasks + 16u * ctx.r[0];
    ctx.spc = SH_LOAD_U32(ctx.r[1]);
    ctx.ssr = SH_LOAD_U32(ctx.r[1] + 4u);
    ctx.r[8] = SH_LOAD_U32(ctx.r[1] + 8u);
    ctx.r[15] = SH_LOAD_U32(ctx.r[1] + 12u);
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}
static const CodeEntry kTasksEntries[] = {{0, 0x10, sub_8C012200}, {0x40, 0x10, sub_8C012240}};
static const CodeSection kTasksProgram = {"tasks", 0x8C012200, 0x50, nullptr, 0, 0, 0, kTasksEntries, 2, true};

TEST_CASE(to_another_task) {
    Console c;
    c.add(kTasksProgram);
    c->functions().set(kInterruptVector, changing_handler);
    c.word(kTasks + 16, 0x8C012240u);                              // the second task has not begun
    c.word(kTasks + 20, kSrMd);
    c.word(kTasks + 24, 0x8C020304u);
    c.word(kTasks + 28, 0x8CFF0000u);
    c->start(0x8C012200);
    c.open();
    c.ctx().r[8] = 0x8C020300u;
    Alarm tick(c->clock(), [&](uint64_t when) { c->raise(4); tick.at(when + 1000); });
    tick.at(1000);
    CHECK(c->run_until(200000));
    const uint32_t one = c.word(0x8C020300), two = c.word(0x8C020304);
    CHECK_EQ(c.lines.taken.size(), size_t(199));                   // the one of cycle 200000 waits for the next run
    CHECK(one > 9700 && two > 9700);                               // half of the time each
    CHECK_EQ(uint64_t(one + two) * 10 + 20 * c.lines.taken.size(), c.ctx().cycles);          // and no turn is lost or done twice
    CHECK_EQ(c.ctx().nesting, 0u);
}

// The handler gives the program another place to go on. The frames of the loop go away by themselves.
SH_FUNC(leaving_handler) {
    SH_ENTER(0x8C00FA00)
    ctx.spc = 0x8C012100u;
    ctx.ssr = kSrMd | kSrBl;
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}
TEST_CASE(somewhere_else) {
    Console c;
    c.add(kTurnsProgram);
    c.add(kOpens);
    c->functions().set(kInterruptVector, leaving_handler);
    c.open();
    c->raise(3);
    CHECK(!c->run_until(5000));
    CHECK_EQ(c.word(kTurns), 0u);
    CHECK_EQ(c.ctx().cycles, uint64_t(20 + 204 + 3));
}

// A handler that asks to leave (a host function calls Machine::stop), and works on a little.
static void leave(Context& ctx) { nue::legacy::sh::service<Machine>(ctx, kMachine).stop(); }
SH_FUNC(stopping_handler) {
    SH_ENTER(0x8C00FA00)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    ctx.r[1] = 0x8C0000E0u;
    { const uint32_t target = ctx.r[1]; ctx.pr = 0x8C00FA08u; ctx.cycles += 8u; SH_CALL_INDIRECT(target, 0x8C00FA08) }
loc_8C00FA08:
    SH_CHECKPOINT(0x8C00FA0A, 2)
loc_8C00FA0A:
    SH_STORE_U32(kHandled, SH_LOAD_U32(kHandled) + 1u);
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    ctx.cycles += 10u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C00FA08) SH_RESUME_CASE(8C00FA0A) SH_RESUME_END
}
static const CodeEntry kStoppingEntries[] = {{0, 0x20, stopping_handler}};
static const CodeSection kStopping = {"stopping", kInterruptVector, 0x20, nullptr, 0, 0, 0, kStoppingEntries, 1, true};

TEST_CASE(stopped_inside_a_handler) {
    Console c;
    c.add(kTurnsProgram);
    c.add(kStopping);
    c->functions().set(0x8C0000E0, &guest_function<Env, &leave>);
    c.open();
    Alarm alarm(c->clock(), [&](uint64_t) { c->raise(6); });
    alarm.at(500);
    CHECK(!c->run_until(10000));
    CHECK(c->stopped());
    CHECK_EQ(c.ctx().cycles, uint64_t(510));                       // at the first checkpoint
    CHECK_EQ(c.ctx().pc, 0x8C00FA0Au);                             // in the middle of the handler, and nobody is on the host's stack
    CHECK((c.ctx().sr & kSrBl) != 0);
    CHECK_EQ(c.word(kHandled), 0u);
    CHECK(!c->run_until(20000));                                   // it stays so
    CHECK_EQ(c.ctx().cycles, uint64_t(510));
    c->go_on();
    CHECK(c->run_until(1020));
    CHECK_EQ(c.word(kHandled), 1u);
    CHECK_EQ(c.word(kTurns), 100u);
    CHECK_EQ(c.ctx().sr, kSrMd);
    CHECK_EQ(c.ctx().r[15], kStackTop);
}

// The end of a run in the middle of a handler that others may interrupt.
TEST_CASE(a_run_ends_inside_a_handler) {
    Console c;
    c.add(kTurnsProgram);
    c.add(kPatientHandler);
    c.open();
    c->raise(8);
    CHECK(c->run_until(50));
    CHECK_EQ(c.word(kDepth), 1u);
    CHECK_EQ(c.ctx().cycles, uint64_t(50));
    c->raise(12);
    CHECK(c->run_until(500));
    CHECK((c.lines.taken == std::vector<Taken>{{8, 0}, {12, 50}}));
    CHECK_EQ(c.word(kDeepest), 2u);
    CHECK_EQ(c.word(kDepth), 0u);
    CHECK_EQ(c.word(kTurns), 28u);
}

TEST_CASE(without_a_controller) {
    Console c;
    Log log;
    c->set_interrupts(nullptr);
    c.add(kTurnsProgram);
    c.open();
    c->raise(7);
    c->raise(7);
    c->lower(7);
    CHECK(c->run_until(100));
    CHECK_EQ(log.count("line 7 was raised"), 1u);
}

TEST_MAIN_BEGIN
RUN(by_level_and_mask);
RUN(blocked);
RUN(one_inside_another);
RUN(to_another_task);
RUN(somewhere_else);
RUN(stopped_inside_a_handler);
RUN(a_run_ends_inside_a_handler);
RUN(without_a_controller);
TEST_MAIN_END
