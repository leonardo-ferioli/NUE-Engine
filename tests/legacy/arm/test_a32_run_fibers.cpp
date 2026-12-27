// Polls that switch fibers. First as on the Nintendo 3DS: a context for each thread, and the console decides who runs. Then as on the Nintendo DS: one context, the game's own
// code switches the threads, and the console keeps a host stack for each and finds out by the stack pointer (A32Host::other_stack).
#include "a32/landing/hand.hpp"
#include "nue_legacy/arm/fiber.hpp"

#include <iterator>
#include <memory>

using namespace hand;

// fib(r0) in r0, the slow way, and time passes at each start. No landing: whoever comes back finds his frame.
A32_FUNC(fib) {
    A32_POLL(1, 0x1000u);
    if (c.r[0] < 2) A32_RETURN(c.r[14]);
    c.r[13] -= 16;
    A32_STR(c.r[13], c.r[14]);
    A32_STR(c.r[13] + 4, c.r[4]);
    A32_STR(c.r[13] + 8, c.r[5]);
    c.r[4] = c.r[0];
    c.r[0] = c.r[4] - 1;
    A32_CALL(fib, 0x1000u, 0x1010u);
    c.r[5] = c.r[0];
    c.r[0] = c.r[4] - 2;
    A32_CALL(fib, 0x1000u, 0x1020u);
    c.r[0] += c.r[5];
    c.r[1] = A32_LDR(c.r[13]);
    c.r[4] = A32_LDR(c.r[13] + 4);
    c.r[5] = A32_LDR(c.r[13] + 8);
    c.r[13] += 16;
    A32_RETURN(c.r[1]);
}

// ---- a context for each thread
struct Thread {
    std::unique_ptr<A32Core> core;
    Fiber* fiber = nullptr;
    uint32_t n = 0, result = 0;
    bool done = false;
};
static Thread g_threads[5];
static Fiber* g_host;
static uint32_t g_running, g_switches;

static void next_thread() {                                                 // whoever is next in the round and has something to do; the host when nobody has
    const uint32_t before = g_running;
    for (uint32_t i = 1; i <= std::size(g_threads); ++i) {
        const uint32_t t = (before + i) % uint32_t(std::size(g_threads));
        if (g_threads[t].done) continue;
        g_running = t;
        if (t != before) { ++g_switches; fiber_switch(g_threads[before].fiber, g_threads[t].fiber); }
        return;
    }
    fiber_switch(g_threads[before].fiber, g_host);
}
TEST_CASE(a_context_each) {
    Machine m;
    m.code.set(0x1000, &fib);
    m.host.poll = [](A32Context& c, uint8_t*) { c.budget = 3; next_thread(); };
    g_host = fiber_from_thread();
    for (uint32_t t = 0; t < std::size(g_threads); ++t) {
        Thread& me = g_threads[t];
        me.core = std::make_unique<A32Core>(m.host, a32_depth_for(256 << 10));
        me.core->c.code = &m.code;
        me.core->c.read_pages = me.core->c.write_pages = m.pages.data();
        me.core->c.r[13] = kStackTop - t * 0x4000;
        me.core->c.fpscr = (t & 3) << 22;                                   // each rounds its own way
        me.core->c.budget = 1;
        me.n = 10 + t;
        me.fiber = fiber_create(256 << 10, [](void* p) {
            Thread& self = *static_cast<Thread*>(p);
            self.result = a32_call(self.core->c, nullptr, 0x1000, {self.n});
            self.done = true;
            next_thread();
        }, &me);
        CHECK(me.fiber != nullptr);
    }
    g_running = 0;
    fiber_switch(g_host, g_threads[0].fiber);
    const uint32_t expected[] = {55, 89, 144, 233, 377};
    for (uint32_t t = 0; t < std::size(g_threads); ++t) {
        CHECK(g_threads[t].done && g_threads[t].core->c.depth == 0);
        CHECK_EQ(g_threads[t].result, expected[t]);
        CHECK_EQ(g_threads[t].core->c.r[13], kStackTop - t * 0x4000);
        fiber_destroy(g_threads[t].fiber);
    }
    fiber_end_thread(g_host);
    std::printf("  %u switches\n", g_switches);
    CHECK(g_switches > 200);
}

// ---- one context. The scheduler is code of the guest, at 2000. Its list of threads: g_alive, and four words for each at kContexts: r4, r5, sp and where it goes on.
static constexpr uint32_t kGuests = 4, kGuestStack = 0x4000, kContexts = kRam + 0x100;
static uint32_t g_alive[kGuests], g_now, g_results[kGuests], g_ended;
static uint32_t next_alive() { g_stack.look(); do g_now = (g_now + 1) % kGuests; while (!g_alive[g_now]); return kContexts + g_now * 16; }

// First form: `save` returns 0, and once more when somebody loads what it saved. That is how the SDK of the Nintendo DS switches. The place behind the call of it is the one
// landing that the recompiler finds by itself (landings = "auto").
A32_FUNC(save) {
    A32_STR(c.r[0], c.r[4]);
    A32_STR(c.r[0] + 4, c.r[5]);
    A32_STR(c.r[0] + 8, c.r[13]);
    A32_STR(c.r[0] + 12, c.r[14]);
    c.r[0] = 0;
    A32_RETURN(c.r[14]);
}
A32_FUNC(load) {
    c.r[4] = A32_LDR(c.r[0]);
    c.r[5] = A32_LDR(c.r[0] + 4);
    c.r[13] = A32_LDR(c.r[0] + 8);
    c.r[1] = A32_LDR(c.r[0] + 12);
    c.r[0] = 1;
    A32_RETURN(c.r[1]);
}
A32_FUNC(yield) {
    switch (c.r[15]) {
        case 0x2010u: goto L_00002010;
    }
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    c.r[0] = kContexts + g_now * 16;
    A32_CALL(save, 0x2100u, 0x2010u);
L_00002010: ;
    if (c.r[0] == 0) {
        c.r[0] = next_alive();
        A32_CALL(load, 0x2200u, 0x2020u);
        A32_RETURN(0xBAD0u);
    }
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
// Second form: one function that leaves a stack and comes back on another one. When both threads called it from the same place, the frame of the one goes on as the other's:
// that is right for the guest, and mixes the calls that wait. It takes landings = "all".
A32_FUNC(exchange) {
    c.r[0] = kContexts + g_now * 16;
    A32_STR(c.r[0], c.r[4]);
    A32_STR(c.r[0] + 4, c.r[5]);
    A32_STR(c.r[0] + 8, c.r[13]);
    A32_STR(c.r[0] + 12, c.r[14]);
    c.r[0] = next_alive();
    A32_TAIL_KEY(load, 0x2200u);
}

// Like fib, and gives the processor away at each start, even numbers at another place than odd ones.
A32_FUNC(patient_fib) {
    switch (c.r[15]) {
        case 0x3010u: goto L_00003010;
        case 0x3020u: goto L_00003020;
        case 0x3030u: goto L_00003030;
        case 0x3040u: goto L_00003040;
    }
    c.r[13] -= 16;
    A32_STR(c.r[13], c.r[14]);
    A32_STR(c.r[13] + 4, c.r[4]);
    A32_STR(c.r[13] + 8, c.r[5]);
    c.r[4] = c.r[0];
    if (!(c.r[4] & 1)) goto L_even;
    A32_CALL_KEY(0x2000u, 0x3010u);
L_00003010: ;
    goto L_go_on;
L_even: ;
    A32_CALL_KEY(0x2000u, 0x3020u);
L_00003020: ;
L_go_on: ;
    if (c.r[4] < 2) goto L_out;
    c.r[0] = c.r[4] - 1;
    A32_CALL(patient_fib, 0x3000u, 0x3030u);
L_00003030: ;
    c.r[5] = c.r[0];
    c.r[0] = c.r[4] - 2;
    A32_CALL(patient_fib, 0x3000u, 0x3040u);
L_00003040: ;
    c.r[4] = c.r[0] + c.r[5];
L_out: ;
    c.r[0] = c.r[4];
    c.r[1] = A32_LDR(c.r[13]);
    c.r[4] = A32_LDR(c.r[13] + 4);
    c.r[5] = A32_LDR(c.r[13] + 8);
    c.r[13] += 16;
    A32_RETURN(c.r[1]);
}
A32_FUNC(begins) {                                                          // the first function of each thread but the first: patient_fib(9 + its number), and then `ends`
    c.r[0] = 9 + g_now;
    c.r[14] = 0x4000;
    A32_TAIL_KEY(patient_fib, 0x3000u);
}
A32_FUNC(ends) {
    g_results[g_now] = c.r[0];
    g_alive[g_now] = 0;
    if (++g_ended == kGuests) A32_RETURN(0x4100u);                          // `until` of the first run
    c.r[0] = next_alive();
    A32_TAIL_KEY(load, 0x2200u);
}
static const A32Entry kPair[] = {{0x2000, &yield}, {0x2010, &yield}, {0x2100, &save}, {0x2200, &load}, {0x3000, &patient_fib}, {0x4000, &ends}, {0x5000, &begins}};
static const A32Entry kSingle[] = {{0x2000, &exchange}, {0x2200, &load}, {0x3000, &patient_fib}, {0x3010, &patient_fib}, {0x3020, &patient_fib}, {0x3030, &patient_fib},
                                   {0x3040, &patient_fib}, {0x4000, &ends}, {0x5000, &begins}};
static const A32Module kPairModule = module_of("save_and_load", kPair), kSingleModule = module_of("exchange", kSingle);

// ---- and the console's side of it
struct HostThread { Fiber* fiber = nullptr; A32Calls calls; };
static HostThread g_stacks[kGuests];
static uint32_t g_here;                                                     // whose host stack runs
static A32Context* g_context;
static void to_stack(A32Context& c, uint32_t t) {
    HostThread &from = g_stacks[g_here], &to = g_stacks[t];
    if (!to.fiber) {
        to.calls = A32Calls(a32_depth_for(256 << 10));
        to.fiber = fiber_create(256 << 10, [](void*) {
            A32Context& g = *g_context;
            a32_run(g, nullptr, g.r[15], kA32HostKey);
            stop("nobody returns there: `ends` goes to another thread");
        }, nullptr);
    }
    g_here = t;
    ++g_switches;
    a32_change_calls(c, from.calls, to.calls);
    fiber_switch(from.fiber, to.fiber);
}
static void run_threads(const A32Module& module) {
    Machine m;
    A32Context& c = m.c;
    m.code.attach(module);
    m.host.other_stack = [](A32Context& g, uint8_t*) {
        const uint32_t t = g.r[15] == 0x4100 ? 0 : (kStackTop - g.r[13]) / kGuestStack;         // the end is the first stack's
        if (t == g_here) return false;
        to_stack(g, t);
        return true;
    };
    g_context = &c;
    g_switches = g_here = g_now = g_ended = 0;
    g_stacks[0].fiber = fiber_from_thread();
    [[maybe_unused]] uint8_t* const base = nullptr;
    for (uint32_t t = 0; t < kGuests; ++t) {                                // the game makes its threads
        g_alive[t] = 1;
        g_results[t] = 0;
        A32_STR(kContexts + t * 16 + 8, kStackTop - t * kGuestStack - 0x20);
        A32_STR(kContexts + t * 16 + 12, 0x5000u);
    }
    c.r[13] = kStackTop - 0x20;
    CHECK(a32_run(c, nullptr, 0x5000, 0x4100));
    const uint32_t expected[] = {34, 55, 89, 144};
    for (uint32_t t = 0; t < kGuests; ++t) CHECK_EQ(g_results[t], expected[t]);
    CHECK_EQ(g_ended, kGuests);
    CHECK(g_here == 0 && c.depth == 0);
    std::printf("  %u times to another host stack\n", g_switches);
    CHECK(g_switches > 200);
    for (uint32_t t = 1; t < kGuests; ++t) { fiber_destroy(g_stacks[t].fiber); g_stacks[t] = HostThread(); }
    fiber_end_thread(g_stacks[0].fiber);
    g_stacks[0] = HostThread();
}
TEST_CASE(save_and_load) { run_threads(kPairModule); }
TEST_CASE(exchange_of_stacks) { run_threads(kSingleModule); }

// The same guest without a fiber: with every place in the table it needs none, and the host's stack stays small.
TEST_CASE(without_fibers) {
    Machine m;
    A32Context& c = m.c;
    m.code.attach(kSingleModule);
    g_now = g_ended = 0;
    [[maybe_unused]] uint8_t* const base = nullptr;
    for (uint32_t t = 0; t < kGuests; ++t) {
        g_alive[t] = 1;
        A32_STR(kContexts + t * 16 + 8, kStackTop - t * kGuestStack - 0x20);
        A32_STR(kContexts + t * 16 + 12, 0x5000u);
    }
    c.r[13] = kStackTop - 0x20;
    CHECK(a32_run(c, nullptr, 0x5000, 0x4100));
    const uint32_t expected[] = {34, 55, 89, 144};
    for (uint32_t t = 0; t < kGuests; ++t) CHECK_EQ(g_results[t], expected[t]);
    CHECK_EQ(c.depth, 0u);
    std::printf("  %zu bytes of the host's stack\n", g_stack.used());
    CHECK(g_stack.used() < 32768);
}

TEST_MAIN_BEGIN
RUN(a_context_each);
RUN(save_and_load);
RUN(exchange_of_stacks);
RUN(without_fibers);
TEST_MAIN_END
