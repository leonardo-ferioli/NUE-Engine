// Whose floating point mode is on: the guest's in the guest's code, the host's everywhere else. One third tells them apart (third(), bridge_support.hpp).
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {
uint32_t g_in_a_service = 0;
void service_of_the_host() { g_in_a_service = third(); }
uint32_t g_in_the_guest[4] = {};
}  // namespace

// Divides, asks a device, sends a queue, calls a host function, changes the mode: and divides again after each.
SH_FUNC(sub_8C012600) {
    SH_ENTER(0x8C012600)
    SH_CHECKPOINT(0x8C012600, 0)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    g_in_the_guest[0] = third();
    SH_STORE_U32(0xA05F8000u, 1u);
    ctx.r[0] = SH_LOAD_U32(0xA05F8004u);
    SH_PREF(0xE0000000u, 0x8C012608)
loc_8C012608:
    g_in_the_guest[1] = third();
    ctx.r[1] = 0x8C0000E0u;
    { const uint32_t target = ctx.r[1]; ctx.pr = 0x8C01260Eu; ctx.cycles += 9u; SH_CALL_INDIRECT(target, 0x8C01260E) }
loc_8C01260E:
    g_in_the_guest[2] = third();
    SH_WRITE_FPSCR(0x00040000u);                                   // to the nearest
    SH_CHECKPOINT(0x8C012614, 200)
loc_8C012614:
    g_in_the_guest[3] = third();
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012608) SH_RESUME_CASE(8C01260E) SH_RESUME_CASE(8C012614) SH_RESUME_END
}
static const CodeEntry kFloatEntries[] = {{0, 0x20, sub_8C012600}};
static const CodeSection kFloat = {"float", 0x8C012600, 0x20, nullptr, 0, 0, 0, kFloatEntries, 1, true};

static void check(Console& c, const Registers& registers, const Stream& stream, uint32_t in_the_event) {
    CHECK_EQ(g_in_the_guest[0], kThirdToZero);
    CHECK_EQ(registers.thirds.size(), size_t(2));
    for (const uint32_t t : registers.thirds) CHECK_EQ(t, kThirdNearest);
    CHECK_EQ(stream.thirds.size(), size_t(1));
    for (const uint32_t t : stream.thirds) CHECK_EQ(t, kThirdNearest);
    CHECK_EQ(g_in_the_guest[1], kThirdToZero);                     // and back
    CHECK_EQ(g_in_a_service, kThirdNearest);
    CHECK_EQ(g_in_the_guest[2], kThirdToZero);
    CHECK_EQ(in_the_event, kThirdNearest);
    CHECK_EQ(g_in_the_guest[3], kThirdNearest);                    // what the program itself asked for
    CHECK_EQ(third(), kThirdNearest);
    CHECK_EQ(c.ctx().fpscr, 0x00040000u);
}

TEST_CASE(who_divides_how) {
    CHECK_EQ(third(), kThirdNearest);
    for (const bool as_a_program : {false, true}) {
        Console c;
        Registers registers;
        Stream stream;
        c->devices().add(0x005F8000, 0x2000, registers, "registers");
        c->devices().add(0x10000000, 0x04000000, stream, "stream");
        c.add(kFloat);
        c->functions().set(0x8C0000E0, &guest_function<Env, &service_of_the_host>);
        uint32_t in_the_event = 0;
        Alarm alarm(c->clock(), [&](uint64_t) { in_the_event = third(); });
        alarm.at(100);
        g_in_a_service = 0;
        for (uint32_t& t : g_in_the_guest) t = 0;
        c->start(0x8C012600);
        CHECK_EQ(third(), kThirdNearest);                          // the program's mode is in its registers only
        if (as_a_program) CHECK(!c->run_until(1000));
        else c->call<Env>(0x8C012600);
        check(c, registers, stream, in_the_event);
    }
}

// The end of a run in the middle of the program: the host has its own mode in between, and the program its own again.
TEST_CASE(between_two_runs) {
    Console c;
    Registers registers;
    Stream stream;
    c->devices().add(0x005F8000, 0x2000, registers, "registers");
    c->devices().add(0x10000000, 0x04000000, stream, "stream");
    c.add(kTurnsProgram);
    c.add(kFloat);
    CHECK(c->run_until(50));
    CHECK_EQ(third(), kThirdNearest);
    CHECK_EQ(c.ctx().fpscr, kFpscrAtStart);
    c->functions().set(0x8C0000E0, &guest_function<Env, &service_of_the_host>);
    c->start(0x8C012600);
    c.bus().raise(1);                                              // the first checkpoint has something to do
    CHECK(c->run_until(55));
    CHECK_EQ(third(), kThirdNearest);
    CHECK_EQ(c.ctx().pc, 0x8C012614u);
    CHECK(!c->run_until(1000));
    CHECK_EQ(g_in_the_guest[0], kThirdToZero);
    CHECK_EQ(g_in_the_guest[3], kThirdNearest);
}

// A program whose first act is a call to nowhere: what machine::fatal does here, throwing through the machine, leaves the host as it was.
TEST_CASE(after_a_bad_end) {
    Console c;
    c->start(0x8C500000);
    CHECK(!fatal_text([&] { c->run_until(100); }).empty());
    CHECK_EQ(third(), kThirdNearest);
}

TEST_MAIN_BEGIN
RUN(who_divides_how);
RUN(between_two_runs);
RUN(after_a_bad_end);
TEST_MAIN_END
