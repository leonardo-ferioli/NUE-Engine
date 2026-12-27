// Runs the guest a hundred thousand times round each of its ways, and looks at the host's stack meanwhile.
#include "a32/landing/hand.hpp"
#include "landing4.h"
#include "landing5.h"
#include "nue_legacy/arm/fiber.hpp"

#include <iterator>

using namespace hand;

static const std::string kLandings = LANDINGS;                              // auto, all, none
static constexpr uint32_t kRoom = kRam + 0x8000, kTimes = 100000;

struct Guest : Machine {
    Program p;
    Guest(const std::filesystem::path& folder, const A32Module& module) : p(program(folder, module.name)) {
        load(p, module);
        code.set(0x0F000000, [](A32Context& g, uint8_t*) { g_stack.look(); g.r[0] = g.r[1] = g.r[2] = g.r[3] = g.r[12] = 0xDEAD; g.r[15] = g.r[14]; });
    }
    uint32_t call(const char* name, std::initializer_list<uint32_t> arguments) {
        g_stack = HostStack();
        c.r[13] = kStackTop;
        const uint32_t answer = a32_call(c, nullptr, key(p, name), arguments);
        CHECK_EQ(c.depth, 0u);
        CHECK_EQ(c.r[13], kStackTop);
        return answer;
    }
};

// ---- fibers for the three threads of the guest, as a bridge keeps them: who a stack pointer belongs to is a matter of its range
struct Stack { Fiber* fiber = nullptr; A32Calls calls; };
static Stack g_stacks[3];
static uint32_t g_here, g_switches;
static A32Context* g_context;
static bool other_stack(A32Context& c, uint8_t*) {
    const uint32_t sp = c.r[13], owner = sp > kRoom && sp <= kRoom + 0xC00 ? (sp - kRoom - 1) / 0x400 : 0;      // 0x401 to 0x800: the second one
    if (owner == g_here) return false;
    Stack &from = g_stacks[g_here], &to = g_stacks[owner];
    if (!to.fiber) {
        to.calls = A32Calls(a32_depth_for(256 << 10));
        to.fiber = fiber_create(256 << 10, [](void*) {
            a32_run(*g_context, nullptr, g_context->r[15], kA32HostKey);
            stop("a thread of the guest ended, and they never do");
        }, nullptr);
    }
    g_here = owner;
    ++g_switches;
    a32_change_calls(c, from.calls, to.calls);
    fiber_switch(from.fiber, to.fiber);
    return true;
}

static void run(const std::filesystem::path& folder, const A32Module& module) {
    std::printf("%s, landings = %s\n", module.name, kLandings.c_str());
    Guest g(folder, module);
    const auto same = [&](const char* name, size_t limit = 4096) {
        std::printf("  %s: %zu bytes of the host's stack from the first time to the last\n", name, g_stack.used());
        CHECK(g_stack.high != 0 && g_stack.used() < limit);
    };
    CHECK_EQ(g.call("pops", {kTimes}), 5 * kTimes);
    same("pops");
    CHECK_EQ(g.call("states", {kTimes}), kTimes / 2 * 101);
    same("states");

    constexpr uint32_t kDeep = 1000;
    CHECK_EQ(g.call("deep", {kDeep}), kDeep * (kDeep + 1) / 2);
    std::printf("  deep: %zu bytes of the host's stack for a call\n", g_stack.used() / kDeep);
    CHECK(g_stack.used() < size_t(kDeep) * 512);                            // what a32_depth_for() counts with

    if (kLandings == "none") {
        const uint32_t place = key(g.p, "tries") + 28;
        char option[64];
        std::snprintf(option, sizeof option, "landing_points = [0x%x], or landings = \"all\"", place);
        const std::string said = stopped([&] { g.call("tries", {kRoom, 1, 7}); });
        CHECK(has(said, option) && has(said, "behind a call"));
        return;
    }
    CHECK_EQ(g.call("tries", {kRoom, kTimes, 7}), 7 * kTimes);
    same("tries");
    CHECK_EQ(g.call("t_tries", {kRoom}), 37u);

    const bool fibers = kLandings == "auto";                                // the calls of a thread wait on a host stack, or are places of the table
    if (fibers) {
        g.host.other_stack = &other_stack;
        g_context = &g.c;
        g_stacks[0].fiber = fiber_from_thread();
        g_here = g_switches = 0;
    }
    constexpr uint32_t kTurns = 20000;
    CHECK_EQ(g.call("threads", {kRoom, kTurns}), kTurns);
    CHECK(g.word(kRoom + 8) == 2 * kTurns - 1 && g.word(kRoom + 12) == 2 * kTurns - 1);
    if (!fibers) { same("threads", 16384); return; }
    CHECK_EQ(g_switches, 3 * kTurns);
    CHECK_EQ(g_here, 0u);
    for (uint32_t t = 1; t < std::size(g_stacks); ++t) fiber_destroy(g_stacks[t].fiber);
    fiber_end_thread(g_stacks[0].fiber);
    for (Stack& s : g_stacks) s = Stack();
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    run(argv[1], landing4_module);
    run(argv[1], landing5_module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
