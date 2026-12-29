// Jumps into the middle of recompiled functions that wait on the host's stack.
#include "guest.h"

#include "a64/landing/hand.hpp"

#include <memory>

using namespace hand;

static std::filesystem::path g_folder;
static std::unique_ptr<Loaded> g_guest;
static uint64_t g_visit;
static constexpr uint64_t kThrow = 0x7F0000000000, kThrough = 0x7F0000000010;
static constexpr uint32_t kFrame = 48;
static int g_held, g_most_held, g_let_go;

// The test's own unwinder. It does what the C++ library of a guest does with the unwind records: reads the registers that each function saved, from the innermost one
// outwards, until it is in the activation that catches; then all registers are those of that place, and it goes to the landing pad.
static uint64_t throws(A64Context& c, uint64_t, uint64_t catcher) {
    A64Context there = c;
    while (there.x[19] != catcher) {                                        // the depth of an activation is in its x19
        const uint64_t frame = there.x[29], back = peek<uint64_t>(frame + 8);
        if (back != g_visit + 0x34 && back != kA64HostAddress) return 7;    // out of `visit`: nobody catches
        there.x[19] = peek<uint64_t>(frame + 16), there.x[20] = peek<uint64_t>(frame + 24), there.x[21] = peek<uint64_t>(frame + 32);
        there.x[29] = there.x[31] = peek<uint64_t>(frame);
        if (!there.x[29]) return 7;                                         // the last one had been called by the test
    }
    for (int n = 19; n < 32; ++n) c.x[n] = there.x[n];
    c.x[0] = 100000, c.x[1] = 1;                                            // the exception, and which of the catches
    a64_go(c, g_visit + 0x48);
    CHECK(false);
    return 0;
}
// A host function in the middle: qsort with a guest's comparison, a list that calls back for each entry. It holds something.
static uint64_t through(A64Context& c, uint64_t depth, uint64_t catcher) {
    struct Held { Held() { g_most_held = std::max(g_most_held, ++g_held); } ~Held() { --g_held; ++g_let_go; } } const held;
    return a64_call<uint64_t>(c, g_visit, depth, catcher) + 100;
}

TEST_CASE(landing_pads) {
    A64Code code;
    code.attach(g_guest->module(), g_guest->base);
    code.set(kThrow, &a64_host<&throws>);
    code.set(kThrough, &a64_host<&through>);
    g_visit = g_guest->at("visit");
    CHECK(code.resume_point(g_visit + 0x48) && !code.resume_point(g_visit));
    Thread t(code);
    const uint64_t sp = t.c.x[31];
    uint32_t wrong = 0;
    for (uint32_t depth = 0; depth <= 12; ++depth) for (uint32_t catcher = 0; catcher <= depth + 1; ++catcher) for (const uint32_t hosts : {0x0000u, 0x0008u, 0x0554u, 0x1FFEu}) {
        for (uint32_t n = 0; n <= depth; ++n) poke(g_guest->base + 0x1000 + n * 8, !n ? kThrow : hosts >> n & 1 ? kThrough : g_visit);
        uint64_t wanted = catcher <= depth ? 100000 + 1000 + 2 * catcher : 7 + 1;                                         // in the one that catches, or in the innermost one
        uint32_t between = 0;
        for (uint32_t n = 1; n <= depth; ++n) {
            if (n > catcher || catcher > depth) wanted += 1 + (hosts >> n & 1 ? 100 : 0);
            between += hosts >> n & 1;
        }
        g_held = g_most_held = g_let_go = 0;
        t.c.x[19] = 0x19, t.c.x[20] = 0x20, t.c.x[21] = 0x21, t.c.x[29] = 0;
        const uint64_t got = a64_call<uint64_t>(t.c, g_visit, depth, catcher);
        const bool kept = t.c.x[19] == 0x19 && t.c.x[20] == 0x20 && t.c.x[21] == 0x21 && t.c.x[31] == sp;
        if (got == wanted && kept && g_held == 0 && g_most_held == int(between) && g_let_go == int(between)) continue;
        if (++wrong < 5) std::printf("  depth %u, caught at %u, hosts %x: %llu, not %llu; %d of %u held things let go\n", depth, catcher, hosts, static_cast<unsigned long long>(got),
                                     static_cast<unsigned long long>(wanted), g_let_go, between);
    }
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(setjmp_over_two_levels) {
    A64Code code;
    code.attach(g_guest->module(), g_guest->base);
    Thread t(code);
    const uint64_t buffers = g_guest->base + 0x1100, sp = t.c.x[31];
    for (uint64_t x = 0; x < 100; ++x) {
        CHECK_EQ(a64_call<uint64_t>(t.c, g_guest->at("outer"), buffers, x), 51 + 2 * x);
        CHECK_EQ(t.c.x[31], sp);
    }
    // The buffer of a function that is over: nobody waits there. On the console this is a crash some time later; here it says at once what it is.
    t.c.x[0] = buffers, t.c.x[1] = 9;
    const std::string said = stopped([&] { a64_start(t.c, g_guest->at("leave")); });
    const uint64_t back = peek<uint64_t>(buffers + 88) - g_guest->base;
    char place[32];
    std::snprintf(place, sizeof place, "guest+0x%llx", static_cast<unsigned long long>(back));
    CHECK(back > g_guest->at("outer") - g_guest->base && back < g_guest->at("inner") - g_guest->base);
    CHECK(has(said, std::string("a jump into the middle of a function that does not run any more, to ") + place) && has(said, "  x0  0000000000000009"));
    // Through a call from the host it passes: somebody further out may wait.
    t.c.x[31] = sp;
    bool passed = false;
    try { a64_call(t.c, g_guest->at("leave"), buffers, 9); } catch (const A64Resume& r) { passed = r.target == g_guest->base + back; }
    CHECK(passed);
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_folder = argv[1];
    g_guest = std::make_unique<Loaded>(g_folder, "guest", guest_module);
    RUN(landing_pads);
    RUN(setjmp_over_two_levels);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
