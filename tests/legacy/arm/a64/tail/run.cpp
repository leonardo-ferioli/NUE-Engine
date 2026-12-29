// Ten million jumps of each kind out of one recompiled function into the next, and where the host's stack is before and after them. A frame kept for each would take more
// stack than there is.
#include "guest.h"

#include "a64/landing/hand.hpp"

#include <chrono>

using namespace hand;

static std::filesystem::path g_folder;
static HostStack g_stack;
static uint64_t g_back;
static int g_looks;

[[gnu::noinline]] static uint64_t look(uint64_t left, uint64_t sum) { g_stack.look(); ++g_looks; return left ? 0 : sum; }
static void hop(A64Context& c) {
    if (c.x[0]) { --c.x[0]; c.x[1] += 2; }
    a64_go(c, g_back);
}

TEST_CASE(ten_million_of_each) {
    A64Code code;
    const Loaded guest(g_folder, "guest", guest_module);
    code.attach(guest.module(), guest.base);
    code.set(0x7F0000000000, &a64_host<&look>);
    code.set(0x7F0000000010, &hop);
    g_back = guest.at("to_host");
    const uint64_t slots[] = {0x7F0000000000, guest.at("br_one"), guest.at("br_two"), guest.at("stub_one"), guest.at("stub_two"), guest.at("waits"), 0x7F0000000010};
    poke(guest.base + 0x1000, slots);
    Thread t(code);
    constexpr uint64_t kJumps = 10000000;
    const struct { const char* name; const char* what; uint64_t sum; } kinds[] = {
        {"b_one", "b", kJumps / 2 * 3}, {"br_one", "br", kJumps / 2 * 3}, {"stub_one", "b to a stub", kJumps / 2 * 3}, {"waits", "br out of a function with a resume point", kJumps},
        {"to_host", "br, and a64_go in a function of the host", kJumps / 2 * 3}};
    for (const auto& kind : kinds) {
        g_stack = HostStack();
        g_looks = 0;
        const uint64_t sp = t.c.x[31];
        const auto start = std::chrono::steady_clock::now();
        CHECK_EQ(a64_call<uint64_t>(t.c, guest.at("run"), kJumps, guest.at(kind.name)), kind.sum);
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / kJumps;
        std::printf("  | %s | %.1f |\n", kind.what, ns);
        CHECK_EQ(g_looks, 2);
        CHECK(g_stack.used() < 4096);
        CHECK_EQ(t.c.x[31], sp);
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_folder = argv[1];
    RUN(ten_million_of_each);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return 1;                                                               // for one run: ctest shows what a test printed when it fails
}
