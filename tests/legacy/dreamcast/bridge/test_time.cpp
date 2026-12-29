// The time of the machine: runs that end, `sleep`, host functions that wait, and that a program run in pieces is the program run at once.
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

using Taken = Controller::Taken;

TEST_CASE(until_a_time) {
    Console c;
    c.add(kTurnsProgram);
    CHECK_EQ(c.ctx().pc, kProgram);
    CHECK(c->run_until(1000));
    CHECK_EQ(c->now(), uint64_t(1000));
    CHECK_EQ(c.word(kTurns), 100u);
    CHECK_EQ(c.ctx().pc, 0x8C010002u);                             // where it goes on
    CHECK(c->run_until(1000));                                     // that time is here already
    CHECK(c->run_until(400));
    CHECK_EQ(c.word(kTurns), 100u);
    CHECK(c->run_until(1995));                                     // the program is left where it can be: at the end of the turn
    CHECK_EQ(c->now(), uint64_t(2000));
    CHECK(c->run_until(2015));                                     // and that does not add up
    CHECK_EQ(c->now(), uint64_t(2020));
    CHECK_EQ(c.word(kTurns), 202u);
}

TEST_CASE(how_a_program_begins) {
    Console c;
    c.add(kTurnsProgram);
    c->run_until(500);
    c.word(0x8C030000, 77);
    c.ctx().r[4] = 5;
    c.ctx().sq[3] = 6;
    c->cache_control(0x21);
    c->stop();
    CHECK(!c->run_until(600));
    c->start(0x8C010002);
    const Context& ctx = c.ctx();
    CHECK_EQ(ctx.pc, 0x8C010002u);
    CHECK_EQ(ctx.r[4], 0u);
    CHECK_EQ(ctx.r[15], 0x8D000000u);
    CHECK_EQ(ctx.vbr, 0x8C00F400u);
    CHECK_EQ(ops::status::read_sr(ctx), 0x500000F0u);              // privileged, blocked, the mask at 15
    CHECK_EQ(ctx.fpscr, 0x00040001u);
    CHECK_EQ(ctx.sq[3], 0u);
    CHECK(ctx.scratch == nullptr);
    CHECK_EQ(c.word(0x8C030000), 77u);                             // memory stays, and time goes on
    CHECK_EQ(c->now(), uint64_t(500));
    CHECK(!c->stopped());
    CHECK(c->run_until(600));
    CHECK_EQ(c.word(kTurns), 60u);
}

TEST_CASE(asleep) {
    Console c;
    c.add(kSleepProgram);
    c.add(kQuickHandler);
    c->start(0x8C010100);
    c.open(4);
    Alarm wakes(c->clock(), [&](uint64_t when) { c->raise(9); wakes.at(when + 1000); });
    Alarm does_not(c->clock(), [&](uint64_t) { c->raise(3); });
    wakes.at(700);
    does_not.at(300);                                              // behind the mask: the processor sleeps on
    CHECK(c->run_until(500));
    CHECK_EQ(c->now(), uint64_t(500));
    CHECK_EQ(c.word(kTurns), 0u);
    CHECK(c->run_until(3000));
    CHECK((c.lines.taken == std::vector<Taken>{{9, 700}, {9, 1700}, {9, 2700}}));                  // to the cycle: nobody was running
    CHECK_EQ(c.word(kTurns), 3u);
    CHECK_EQ(c.word(kHandled), 3u);
    CHECK_EQ(c.ctx().pc, 0x8C010104u);
}

// A processor that sleeps takes an interrupt with SR.BL set too.
TEST_CASE(asleep_and_blocked) {
    Console c;
    c.add(kSleepProgram);
    c.add(kQuickHandler);
    c->start(0x8C010100);
    ops::status::write_sr<Profile::sh4>(c.ctx(), kSrMd | kSrBl);
    c.ctx().yield_at = 0;
    Alarm alarm(c->clock(), [&](uint64_t) { c->raise(2); });
    alarm.at(90);
    CHECK(c->run_until(200));
    CHECK((c.lines.taken == std::vector<Taken>{{2, 90}}));
    CHECK_EQ(c.word(kTurns), 1u);
    CHECK_EQ(c.ctx().sr, kSrMd | kSrBl);
}

TEST_CASE(asleep_for_good) {
    Console c;
    Log log;
    c.add(kSleepProgram);
    c->start(0x8C010100);
    c.open();
    for (uint64_t frame = 1; frame <= 5; ++frame) CHECK(c->run_until(frame * 1000));               // somebody else can still wake it
    CHECK_EQ(c->now(), uint64_t(5000));
    CHECK_EQ(log.count("sleep waits at 8C010104"), 1u);
    // In a function that the host waits for nobody can.
    c.ctx().pc = 0x8C010104;
    const std::string text = fatal_text([&] { static_cast<nue::legacy::sh::Host&>(*c.unit).sleep(c.ctx(), c->base()); });
    CHECK(holds(text, "sleep waits for something that never comes, at 8C010104"));
}

// ---------------------------------------------------------------------------------------------------- a host function that waits
struct Drive { bool ready = false; unsigned asked = 0; } g_drive;
static Jump wait_for_the_drive(Context& ctx) {
    ++g_drive.asked;
    if (!g_drive.ready) return {};                                 // ctx.pc is this function's own address
    g_drive.ready = false;
    ctx.r[0] = 1234;
    ctx.pc = ctx.pr;
    return {};
}

// *(kSeen) = wait_for_the_drive(); return
SH_FUNC(sub_8C012300) {
    SH_ENTER(0x8C012300)
    SH_CHECKPOINT(0x8C012300, 0)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    ctx.r[1] = 0x8C0000E4u;
    { const uint32_t target = ctx.r[1]; ctx.pr = 0x8C012308u; ctx.cycles += 7u; SH_CALL_INDIRECT(target, 0x8C012308) }
loc_8C012308:
    SH_STORE_U32(kSeen, ctx.r[0]);
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; ctx.cycles += 4u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012308) SH_RESUME_END
}
static const CodeEntry kWaitsEntries[] = {{0, 0x20, sub_8C012300}};
static const CodeSection kWaits = {"waits", 0x8C012300, 0x20, nullptr, 0, 0, 0, kWaitsEntries, 1, true};

TEST_CASE(a_host_function_that_waits) {
    Console c;
    g_drive = {};
    c.add(kWaits);
    c.add(kQuickHandler);
    c->functions().set(0x8C0000E4, &guest_function<Env, &wait_for_the_drive>);
    c->start(0x8C012300);
    c.open();
    Alarm other(c->clock(), [&](uint64_t) { c->raise(5); });
    Alarm ready(c->clock(), [&](uint64_t) { g_drive.ready = true; });
    other.at(1000);
    ready.at(5000);
    CHECK(c->run_until(3000));
    CHECK_EQ(c->now(), uint64_t(3000));
    CHECK((c.lines.taken == std::vector<Taken>{{5, 1000}}));       // interrupts come through while it waits
    const unsigned asked = g_drive.asked;
    CHECK(asked <= 5);                                             // and it is not asked without a reason
    CHECK(c->run_until(4000));
    CHECK_EQ(g_drive.asked, asked);
    CHECK(!c->run_until(9000));
    CHECK_EQ(c.word(kSeen), 1234u);
    CHECK_EQ(c.ctx().cycles, uint64_t(5004));
}

// ---------------------------------------------------------------------------------------------------- in pieces
// A program with everything in it that has to do with time:
//   for (;;) {
//       mix(timer);  r8 turns of work;                            plain checkpoints
//       while (!flag) ;  flag = 0;  mix(timer);                   a loop that only looks at memory
//       sleep;  mix(timer);
//       mix(wait_for_the_drive());  mix(timer);                   a host function that waits
//       mix(twice_over(r8));  mix(timer);                         a host function that calls the guest
//   }
constexpr uint32_t kTimer = 0xA05F8000u;
SH_FUNC(sub_8C012480) {                                            // uint32_t work(uint32_t turns): a sum that takes its time
    SH_ENTER(0x8C012480)
    SH_CHECKPOINT(0x8C012480, 0)
    ctx.r[0] = 1u;
loc_8C012482:
    ctx.r[0] = ctx.r[0] * 5u + ctx.r[4];
    ctx.r[4] -= 1u;
    if (ctx.r[4] != 0u) { SH_CHECKPOINT(0x8C012482, 7) goto loc_8C012482; }
    { const uint32_t target = ctx.pr; ctx.cycles += 9u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012482) SH_RESUME_END
}
SH_FUNC(sub_8C0124C0) {                                            // void mix(uint32_t v): trace = trace * 33 ^ v ^ timer
    SH_ENTER(0x8C0124C0)
    SH_STORE_U32(kTrace, (SH_LOAD_U32(kTrace) * 33u) ^ ctx.r[4] ^ SH_LOAD_U32(kTimer));
    { const uint32_t target = ctx.pr; ctx.cycles += 6u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}
SH_FUNC(sub_8C012400) {
    SH_ENTER(0x8C012400)
    SH_CHECKPOINT(0x8C012400, 0)
    ctx.r[8] = 1u;
loc_8C012402:
    ctx.r[4] = ctx.r[8];
    { ctx.pr = 0x8C012406u; ctx.cycles += 4u; SH_CALL(sub_8C012480, 0x8C012480, 0x8C012406) }
loc_8C012406:
    ctx.r[4] = ctx.r[0];
    { ctx.pr = 0x8C01240Au; ctx.cycles += 3u; SH_CALL(sub_8C0124C0, 0x8C0124C0, 0x8C01240A) }
loc_8C01240A:
    ctx.r[1] = SH_LOAD_U32(kFlag);
    if (ctx.r[1] == 0u) { SH_IDLE(0x8C01240A, 5) goto loc_8C01240A; }
    SH_STORE_U32(kFlag, 0u);
    ctx.r[4] = 1u;
    { ctx.pr = 0x8C012414u; ctx.cycles += 8u; SH_CALL(sub_8C0124C0, 0x8C0124C0, 0x8C012414) }
loc_8C012414:
    ctx.cycles += 1u;
    SH_SLEEP(0x8C012416)
loc_8C012416:
    ctx.r[1] = 0x8C0000E4u;
    { const uint32_t target = ctx.r[1]; ctx.pr = 0x8C01241Au; ctx.cycles += 4u; SH_CALL_INDIRECT(target, 0x8C01241A) }
loc_8C01241A:
    ctx.r[4] = ctx.r[0];
    { ctx.pr = 0x8C01241Eu; ctx.cycles += 3u; SH_CALL(sub_8C0124C0, 0x8C0124C0, 0x8C01241E) }
loc_8C01241E:
    ctx.r[4] = ctx.r[8];
    ctx.r[1] = 0x8C0000E8u;
    { const uint32_t target = ctx.r[1]; ctx.pr = 0x8C012424u; ctx.cycles += 5u; SH_CALL_INDIRECT(target, 0x8C012424) }
loc_8C012424:
    ctx.r[4] = ctx.r[0];
    { ctx.pr = 0x8C012428u; ctx.cycles += 3u; SH_CALL(sub_8C0124C0, 0x8C0124C0, 0x8C012428) }
loc_8C012428:
    ctx.r[8] = (ctx.r[8] * 13u + 7u) & 0xFFu;
    ctx.r[8] += 1u;
    SH_CHECKPOINT(0x8C012402, 6)
    goto loc_8C012402;
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012402) SH_RESUME_CASE(8C012406) SH_RESUME_CASE(8C01240A) SH_RESUME_CASE(8C012414) SH_RESUME_CASE(8C012416) SH_RESUME_CASE(8C01241A) SH_RESUME_CASE(8C01241E)
    SH_RESUME_CASE(8C012424) SH_RESUME_CASE(8C012428) SH_RESUME_END
}
// Counts, mixes the time in, and tells the loop that waits.
SH_FUNC(timing_handler) {
    SH_ENTER(0x8C00FA00)
    SH_STORE_U32(kHandled, SH_LOAD_U32(kHandled) + 1u);
    SH_STORE_U32(kTrace, (SH_LOAD_U32(kTrace) * 31u) ^ SH_LOAD_U32(kTimer));
    SH_STORE_U32(kFlag, 1u);
    ctx.cycles += 23u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}
static const CodeEntry kPiecesEntries[] = {{0, 0x40, sub_8C012400}, {0x80, 0x20, sub_8C012480}, {0xC0, 0x10, sub_8C0124C0}};
static const CodeSection kPieces = {"pieces", 0x8C012400, 0xD0, nullptr, 0, 0, 0, kPiecesEntries, 3, true};

static uint32_t twice_over(Context& ctx, uint32_t turns) {
    Machine& machine = nue::legacy::sh::service<Machine>(ctx, kMachine);
    const uint32_t first = machine.call<Env, uint32_t>(0x8C012480, turns);
    return first ^ machine.call<Env, uint32_t>(0x8C012480, turns + 40);
}

class Timer final : public nue::legacy::machine::Device {
public:
    explicit Timer(nue::legacy::machine::Bus& bus) : bus_(bus) {}
    uint64_t read(uint32_t, unsigned) override { return uint32_t(bus_.now()); }
    void write(uint32_t, uint64_t, unsigned) override {}
private:
    nue::legacy::machine::Bus& bus_;
};

struct Outcome {
    uint64_t cycles;
    uint32_t trace, handled, r8, pc;
    std::vector<Taken> taken;
    bool operator==(const Outcome&) const = default;
};
static Outcome in_pieces_of(uint64_t piece, uint64_t end) {
    Console c;
    Timer timer(c.bus());
    g_drive = {};
    c->devices().add(0x005F8000, 4, timer, "timer");
    c.add(kPieces);
    c->functions().set(kInterruptVector, timing_handler);
    c->functions().set(0x8C0000E4, &guest_function<Env, &wait_for_the_drive>);
    c->functions().set(0x8C0000E8, &guest_function<Env, &twice_over>);
    c->start(0x8C012400);
    c.open(2);
    Alarm often(c->clock(), [&](uint64_t when) { c->raise(9); often.at(when + 997); });
    Alarm seldom(c->clock(), [&](uint64_t when) { c->raise(5); seldom.at(when + 4001); });
    Alarm masked(c->clock(), [&](uint64_t when) { c->raise(1); masked.at(when + 613); });
    Alarm drive(c->clock(), [&](uint64_t when) { g_drive.ready = true; drive.at(when + 1777); });
    often.at(997);
    seldom.at(3000);
    masked.at(613);
    drive.at(1777);
    for (uint64_t at = piece; at < end; at += piece) CHECK(c->run_until(at));
    CHECK(c->run_until(end));
    return {c.ctx().cycles, c.word(kTrace), c.word(kHandled), c.ctx().r[8], c.ctx().pc, c.lines.taken};
}

TEST_CASE(a_run_in_pieces) {
    constexpr uint64_t kEnd = 300000;
    const Outcome whole = in_pieces_of(kEnd, kEnd);
    CHECK(whole.handled > 200);
    CHECK(whole.trace != 0);
    for (const uint64_t piece : {uint64_t(1), uint64_t(7), uint64_t(100), uint64_t(997), uint64_t(3333), uint64_t(50000)}) {
        const Outcome cut = in_pieces_of(piece, kEnd);
        CHECK(cut == whole);
        CHECK_EQ(cut.cycles, whole.cycles);
        CHECK_EQ(cut.trace, whole.trace);
        CHECK_EQ(cut.taken.size(), whole.taken.size());
    }
}

// While a host function waits for the guest nothing can be left, and the run ends behind it.
TEST_CASE(a_run_ends_behind_a_host_function) {
    Console c;
    c.add(kPieces);
    c->functions().set(0x8C0000E8, &guest_function<Env, &twice_over>);
    c->functions().set(0x8C0000E4, &guest_function<Env, &wait_for_the_drive>);
    c->start(0x8C01241E);                                          // in front of the call
    c.open();
    c.ctx().r[8] = 100;
    CHECK(c->run_until(300));
    // 5 for the call, 99 turns and 9, 139 turns and 9; then 3 and 6 for mix(), and 6 to the next checkpoint.
    CHECK_EQ(c.ctx().cycles, uint64_t(5 + 99 * 7 + 9 + 139 * 7 + 9 + 3 + 6 + 6));
    CHECK_EQ(c.ctx().pc, 0x8C012402u);
    CHECK_EQ(c.ctx().nesting, 0u);
}

static void runs_itself(Context& ctx) { nue::legacy::sh::service<Machine>(ctx, kMachine).run_until(1000000); }
TEST_CASE(a_program_that_runs_itself) {
    Console c;
    c->functions().set(0x8C0000EC, &guest_function<Env, &runs_itself>);
    c->start(0x8C0000EC);
    CHECK(holds(fatal_text([&] { c->run_until(1000); }), "run_until was called from inside the program"));
    c->start();                                                    // and nothing is left of it
    c.add(kTurnsProgram);
    CHECK(c->run_until(1000));
    CHECK_EQ(c.word(kTurns), 100u);
}

// A host function that starts another program, as a service of the boot ROM does.
static Jump another(Context& ctx) { nue::legacy::sh::service<Machine>(ctx, kMachine).start(0x8C010000); return {}; }
TEST_CASE(a_program_that_starts_another) {
    Console c;
    c.add(kTurnsProgram);
    c->functions().set(0x8C0000F0, &guest_function<Env, &another>);
    c->start(0x8C0000F0);
    c.ctx().r[8] = 9;
    CHECK(c->run_until(200));
    CHECK_EQ(c.word(kTurns), 20u);
    CHECK_EQ(c.ctx().r[8], 0u);
}

TEST_MAIN_BEGIN
RUN(until_a_time);
RUN(how_a_program_begins);
RUN(asleep);
RUN(asleep_and_blocked);
RUN(asleep_for_good);
RUN(a_host_function_that_waits);
RUN(a_run_in_pieces);
RUN(a_run_ends_behind_a_host_function);
RUN(a_program_that_runs_itself);
RUN(a_program_that_starts_another);
TEST_MAIN_END
