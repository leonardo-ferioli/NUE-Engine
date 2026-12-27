// The console's side: at the polls it enters an exception, runs a handler of the guest and comes back, once nested, and every register and flag of the interrupted code has to be
// as it was. The work must give what it gives undisturbed.
#include "a32/landing/hand.hpp"
#include "interrupt4.h"
#include "interrupt5.h"

using namespace hand;

static constexpr uint32_t kIrqStack = kRam + 0xF00, kCounts = kRam + 0x100;
static uint32_t g_firmware, g_handler, g_vector;                            // keys: a function of the guest that the firmware calls, or one that is entered directly
static uint32_t g_every, g_random, g_taken, g_nested, g_nesting, g_thumb;

// What is interrupted, all of it.
struct Before {
    A32Context c;
    explicit Before(const A32Context& now) : c(now) {}
    void same(const A32Context& now) const {
        for (int n = 0; n < 16; ++n) CHECK_EQ(now.r[n], c.r[n]);
        CHECK(now.n == c.n && now.z == c.z && now.c == c.c && now.v == c.v && now.q == c.q && now.mode == c.mode);
        CHECK(now.depth == c.depth && now.depth_limit == c.depth_limit && now.run == c.run && now.wall == c.wall && now.leaving == 0);
        CHECK(std::memcmp(now.bank_r13_r14[kBankSupervisor], c.bank_r13_r14[kBankSupervisor], 8) == 0);
    }
};

static void through_the_firmware(A32Context& c, uint8_t* base) {            // as the BIOS does it: six words on the stack of IRQ mode
    const A32Place place(c);
    const uint32_t link = (c.r[15] & ~1u) + 4;
    a32_enter_exception(c, kModeIrq, link, c.r[15] & 1);
    c.r[13] -= 24;
    for (uint32_t n = 0; n < 6; ++n) A32_STR(c.r[13] + n * 4, c.r[n < 4 ? n : n == 4 ? 12 : 14]);
    c.r[0] = 0x04000000;
    c.r[14] = kA32HostKey;
    if (!a32_run(c, base, g_firmware, kA32HostKey)) { CHECK(c.leaving != 0); return; }
    for (uint32_t n = 0; n < 6; ++n) c.r[n < 4 ? n : n == 4 ? 12 : 14] = A32_LDR(c.r[13] + n * 4);
    c.r[13] += 24;
    CHECK_EQ(c.r[14], link);
    a32_exception_return(c, base, link - 4);
    CHECK(place.here());
}
static void through_the_vector(A32Context& c, uint8_t* base) {
    const A32Place place(c);
    a32_enter_exception(c, kModeIrq, (c.r[15] & ~1u) + 4, c.r[15] & 1);
    CHECK(!a32_run(c, base, g_vector, kA32HostKey));                        // it never comes to its end: it goes back to the place
    CHECK(place.here());
}
static void poll(A32Context& c, uint8_t* base) {
    c.budget = 1;
    g_stack.look();
    if (c.mode & kIrqOff || g_nesting == 2) return;
    g_random = g_random * 1664525 + 1013904223;                             // one in g_every, and not in step with the guest's loops
    if ((g_random >> 16) % g_every) return;
    const Before before(c);
    ++g_taken;
    g_thumb += c.r[15] & 1;
    if (g_nesting++) ++g_nested;
    (g_vector ? through_the_vector : through_the_firmware)(c, base);
    --g_nesting;
    before.same(c);
}

static void run(const std::filesystem::path& folder, const A32Module& module) {
    std::printf("%s\n", module.name);
    const Program p = program(folder, module.name);
    Machine m;
    A32Context& c = m.c;
    m.load(p, module);
    c.bank_r13_r14[kBankIrq][0] = kIrqStack;
    c.bank_r13_r14[kBankSupervisor][0] = 0x12345678;
    const uint32_t work = key(p, "work");
    g_handler = key(p, "handler");
    const auto call = [&](uint32_t function, std::initializer_list<uint32_t> arguments, uint32_t every) {
        g_random = g_taken = g_nested = g_thumb = 0;
        g_every = every;
        g_stack = HostStack();
        c.budget = 1;
        const uint32_t answer = a32_call(c, nullptr, function, arguments);
        CHECK(c.depth == 0 && c.wall == 0 && c.mode == kModeSystem && c.r[13] == kStackTop && c.bank_r13_r14[kBankIrq][0] == kIrqStack);
        return answer;
    };
    const uint32_t expected = call(work, {300, 0x12345678}, 1);             // the default host's poll does nothing
    CHECK(expected != 0 && g_taken == 0);
    m.host.poll = &poll;

    for (const uint32_t every : {1u, 2u, 7u}) {
        g_firmware = g_handler;
        g_vector = 0;
        const uint32_t before = m.word(kCounts), sum = m.word(kCounts + 4);
        CHECK_EQ(call(work, {300, 0x12345678}, every), expected);
        CHECK(g_taken > 100 && g_nested > 20 && g_thumb > 10);
        CHECK_EQ(m.word(kCounts) - before, g_taken);
        CHECK_EQ(m.word(kCounts + 4) - sum, 15 * g_taken);
        std::printf("  one poll in %u: %u interrupts, %u of them inside another, %u in Thumb code\n", every, g_taken, g_nested, g_thumb);

        g_vector = key(p, "vector");
        const uint32_t count = m.word(kCounts + 8);
        CHECK_EQ(call(work, {300, 0x12345678}, every), expected);
        CHECK_EQ(m.word(kCounts + 8) - count, g_taken);
        CHECK(g_taken > 100 && g_nested == 0);                              // this handler lets nobody in
    }

    // a loop that never ends, and a hundred thousand interrupts that go back into it by themselves: always the same piece of the host's stack
    static A32Host s_counting;
    s_counting = m.host;
    s_counting.poll = [](A32Context& g, uint8_t* base) {
        poll(g, base);
        if (g_taken == 100000) a32_store<A32Memory::Pages, uint32_t>(g, base, kCounts + 12, 1);
    };
    c.host = &s_counting;
    call(key(p, "forever"), {}, 1);
    CHECK(g_taken >= 100000);
    std::printf("  %u interrupts of a loop: %zu bytes of the host's stack\n", g_taken, g_stack.used());
    CHECK(g_stack.used() < 4096);

    // the guest is to end while its handler runs, at both depths
    m.host.poll = [](A32Context& g, uint8_t* base) {
        g.budget = 1;
        if (g.mode & kIrqOff) return;
        if (g_nesting == g_every) { a32_leave(g); return; }
        ++g_nesting;
        through_the_firmware(g, base);
        --g_nesting;
    };
    c.host = &m.host;
    for (g_every = 0; g_every < 3; ++g_every) {
        g_nesting = 0;
        c.budget = 1;
        c.mode = kModeSystem;
        c.r[13] = kStackTop;
        c.bank_r13_r14[kBankIrq][0] = kIrqStack;
        c.r[0] = 300;
        CHECK(!a32_run(c, nullptr, work, kA32HostKey));
        CHECK(c.leaving == 2 && c.depth == 0 && c.wall == 0 && g_nesting == 0);
        a32_stay(c);
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    run(argv[1], interrupt4_module);
    run(argv[1], interrupt5_module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
