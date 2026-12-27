// What nue_legacy/ppc/resume.h promises, with the guest's own setjmp and longjmp, and with a bridge of 20 lines that switches fibers.
#include "guest.h"

#include "flow/machine.hpp"
#include "nue_legacy/ppc/fiber.hpp"
#include "nue_test.h"

#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;
constexpr uint32_t kBuffer = 0x80010000, kFirst = 0x80010100, kSecond = 0x80010200, kLog = 0x80010800;

TEST_CASE(set_and_long_jump) {
    Machine& m = *g_machine;
    m.ctx.r28.u64 = 28;
    m.ctx.r31.u64 = 31;
    m.ctx.f14.f64 = 14.5;
    CHECK_EQ(m.run("catch", kBuffer, 1000, 42), 1042u);
    CHECK_EQ(m.run("catch", kBuffer, 1000, 0), 1001u);                          // longjmp(buf, 0) gives 1
    CHECK_EQ(m.ctx.r1.u32, kStackTop - 0x100);
    CHECK(m.ctx.r28.u32 == 28 && m.ctx.r31.u32 == 31 && m.ctx.f14.f64 == 14.5);
    CHECK_EQ(m.run("retry", kBuffer, 500), 500u);
    CHECK(!ppc_can_resume(m.ctx, kBuffer) && !ppc_saved_context(m.ctx, kBuffer));       // the functions that saved have returned
    CHECK_EQ(m.run("setjmp", kBuffer), 0u);                                     // by its address there is no place to come back to
    CHECK(!ppc_can_resume(m.ctx, kBuffer));
}
TEST_CASE(nobody_saved) {
    Machine& m = *g_machine;
    struct Fatal {};
    set_fatal_handler([](const char*) { throw Fatal(); });
    bool stopped = false;
    try { m.run("longjmp", kBuffer + 4, 1); } catch (const Fatal&) { stopped = true; }
    set_fatal_handler(nullptr);
    CHECK(stopped);
}

// ---- OSSaveContext and OSLoadContext. All threads of the guest work on one context.
HostFiber *g_running, *g_other;
std::map<uint32_t, HostFiber*> g_fibers;                                        // guest context -> the fiber that saved it
uint32_t g_loaded;
int g_wrong;
double own_value(uint32_t context) { return context == kFirst ? 1.5 : 2.5; }

void os_save(PPCContext& ctx, uint8_t*) {
    g_fibers[ctx.r3.u32] = g_running;
    if (!ppc_can_resume(ctx, ctx.r3.u32) || ctx.f20.f64 != own_value(ctx.r3.u32)) ++g_wrong;
    ctx.r3.u64 = 0;
}
void start_other(void*) {
    Machine& m = *g_machine;
    m.ctx.f20.f64 = own_value(kSecond);
    m.ctx.r1.u64 = kStackLow + 0x8000;
    m.ctx.r3.u64 = kSecond;
    m.ctx.r4.u64 = kFirst;
    m.ctx.r5.u64 = kLog;
    m.ctx.r6.u64 = 4;
    ppc_call(m.ctx, m.base, m.at("worker"));
    std::abort();                                                               // the first thread ends before this one
}
void os_load(PPCContext& ctx, uint8_t*) {
    HostFiber* const from = g_running;
    g_loaded = ctx.r3.u32;
    if (!g_fibers.count(g_loaded)) g_running = g_other = fiber_create(256 * 1024, &start_other, nullptr);
    else g_running = g_fibers[g_loaded];
    if (g_running != from) fiber_switch(from, g_running);
    // Back, on this fiber, because somebody loaded a context that it saved. Nothing of the registers is what it was.
    for (int r = 13; r < 32; ++r) ctx.r[r].u64 = 0xDEAD;
    for (int f = 14; f < 32; ++f) ctx.f[f].f64 = -1;
    ctx.lr = ctx.ctr.u64 = 0xDEAD;
    ctx.attention = 7;
    ctx.downcount = 777;
    ppc_resume(ctx, g_loaded);
}
TEST_CASE(threads) {
    Machine& m = *g_machine;
    m.host(0x80003110, &os_save);
    m.host(0x80003118, &os_load);
    HostFiber* const main_fiber = g_running = fiber_from_thread();
    CHECK(main_fiber != nullptr);
    m.ctx.f20.f64 = own_value(kFirst);
    m.ctx.r30.u64 = 30;
    CHECK_EQ(m.run("worker", kFirst, kSecond, kLog, 3), 0x77u);
    CHECK_EQ(g_wrong, 0);
    CHECK_EQ(m.ctx.r30.u32, 30u);
    CHECK_EQ(m.ctx.f20.f64, 1.5);
    CHECK(m.ctx.attention == 7 && m.ctx.downcount == 777);                      // the machine's, and not the thread's
    CHECK_EQ(from_be<uint32_t>(m.base + kLog), 6u);
    for (uint32_t turn = 1; turn <= 6; ++turn) CHECK_EQ(from_be<uint32_t>(m.base + kLog + 4 * turn), turn & 1 ? kFirst : kSecond);
    CHECK(!ppc_can_resume(m.ctx, kFirst));
    CHECK(ppc_can_resume(m.ctx, kSecond));                                      // it still waits
    const PPCContext* const saved = ppc_saved_context(m.ctx, kSecond);
    CHECK(saved && saved->r31.u32 == kSecond && saved->f20.f64 == 2.5);
    fiber_destroy(g_other);
    ppc_forget(m.ctx, kSecond);
    CHECK(!ppc_can_resume(m.ctx, kSecond));
    m.ctx.attention = 0;
    fiber_end_thread(main_fiber);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "program", guest_module));
    if (nue_test::failures()) return 1;
    RUN(set_and_long_jump);
    RUN(nobody_saved);
    RUN(threads);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
