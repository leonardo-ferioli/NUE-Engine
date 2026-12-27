// When too many calls wait: the host's stack is dropped and the guest goes on through the table, or it stops and says what is missing. And what an interrupt gets of a guest
// that is as deep as it may be.
#include "a32/landing/hand.hpp"

using namespace hand;

// sum(r0) = r0 + sum(r0 - 1), eight bytes of the guest's stack for each. Time passes at its start.
A32_FUNC(sum) {
    switch (c.r[15]) {
        case 0x1010u: goto L_00001010;
        case 0x1004u: goto R_00001004;
    }
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    A32_STR(c.r[13] + 4, c.r[0]);
    A32_POLL(1, 0x1004u);
R_00001004: ;
    if (c.r[0] == 0) goto L_out;
    c.r[0] -= 1;
    A32_CALL(sum, 0x1000u, 0x1010u);
L_00001010: ;
    c.r[0] += A32_LDR(c.r[13] + 4);
L_out: ;
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
static const A32Entry kAll[] = {{0x1000, &sum}, {0x1004, &sum}, {0x1010, &sum}}, kNone[] = {{0x1000, &sum}};
static const A32Module kAllModule = module_of("with_landings", kAll), kNoneModule = module_of("without", kNone);

static constexpr uint32_t gauss(uint32_t n) { return uint32_t(uint64_t(n) * (n + 1) / 2); }

TEST_CASE(goes_on) {
    for (const uint32_t limit : {200u, 1000u, 3000u}) {
        Machine m(limit);
        m.code.attach(kAllModule);
        m.host.poll = [](A32Context& c, uint8_t*) { g_stack.look(); c.budget = 1; CHECK(c.depth <= c.depth_limit); };
        m.c.budget = 1;
        CHECK_EQ(a32_call(m.c, nullptr, 0x1000, {100000}), gauss(100000));
        CHECK(m.c.depth == 0 && m.c.depth_limit == limit && m.c.r[13] == kStackTop);
        std::printf("  %u calls at once: %zu bytes of the host's stack, %zu for each\n", limit, g_stack.used(), g_stack.used() / limit);
        CHECK(g_stack.used() < size_t(limit) * 512);                        // what a32_depth_for() counts with
    }
    static_assert(a32_depth_for(1u << 20) > 1000 && a32_depth_for(0) > 0 && a32_depth_for(8u << 20) < (8u << 20) / 256);
}

TEST_CASE(stops) {
    Machine m(200);
    m.code.attach(kNoneModule);
    m.host.name = [](A32Context&, uint32_t address, char* text, uint32_t bytes) { std::snprintf(text, bytes, "Sum%s", address == 0x1000 ? "" : " + 0x10"); return true; };
    CHECK_EQ(a32_call(m.c, nullptr, 0x1000, {150}), gauss(150));
    const std::string said = stopped([&] { a32_call(m.c, nullptr, 0x1000, {1000}); });
    CHECK(has(said, "200 calls of the guest wait at once") && has(said, "00001010 Sum + 0x10 (without, 0x10 behind 00001000)") && has(said, "landings = \"all\""));
    CHECK(has(said, "the same 198 more times") && has(said, "from the host"));
    CHECK_EQ(m.c.depth, 0u);                                                // the stop was an exception here, and the context can go on
    m.c.r[13] = kStackTop;
    m.c.leaving = 0;
    CHECK_EQ(a32_call(m.c, nullptr, 0x1000, {150}), gauss(150));
}

// Somebody who runs the guest from any place, as the interpreter does: then nothing is missing from the table.
TEST_CASE(with_an_interpreter) {
    Machine m(200);
    m.code.attach(kNoneModule);
    static uint32_t s_places;
    s_places = 0;
    m.host.miss = [](A32Context& c, uint8_t* base, uint32_t key) { ++s_places; CHECK_EQ(key, 0x1010u); sum(c, base); };
    CHECK_EQ(a32_call(m.c, nullptr, 0x1000, {1000}), gauss(1000));
    CHECK(s_places >= 800);
}

// ---- an interrupt at every place: it runs a function of the guest of its own, which goes 40 deep, also when the guest is at its limit
static uint32_t g_interrupts;
TEST_CASE(interrupts_at_the_limit) {
    Machine m(100);
    m.code.attach(kAllModule);
    m.host.poll = [](A32Context& c, uint8_t* base) {
        c.budget = 1;
        if (c.mode & kIrqOff) return;
        const A32Place place(c);
        const uint32_t link = (c.r[15] & ~1u) + 4;
        uint32_t kept[15];
        for (int n = 0; n < 15; ++n) kept[n] = c.r[n];
        a32_enter_exception(c, kModeIrq, link, c.r[15] & 1);
        c.r[13] = kRam + 0x8000;
        c.r[0] = 40;
        c.r[14] = kA32HostKey;
        CHECK(a32_run(c, base, 0x1000, kA32HostKey));
        CHECK_EQ(c.r[0], gauss(40));
        CHECK_EQ(c.r[13], kRam + 0x8000);
        c.r[0] = kept[0];
        c.r[1] = kept[1];
        a32_exception_return(c, base, link - 4);
        for (int n = 0; n < 15; ++n) CHECK_EQ(c.r[n], kept[n]);
        CHECK(place.here());
        ++g_interrupts;
    };
    m.c.budget = 1;
    CHECK_EQ(a32_call(m.c, nullptr, 0x1000, {350}), gauss(350));
    CHECK_EQ(g_interrupts, 351u);
    CHECK(m.c.depth == 0 && m.c.depth_limit == 100 && m.c.wall == 0);
}

// The room above the limit ends as well.
TEST_CASE(no_room_for_the_host) {
    Machine m(16);
    m.c.depth_end = 40;
    m.code.set(0x2000, [](A32Context& c, uint8_t* base) {
        const uint32_t back = c.r[14];
        a32_call(c, base, 0x2000);
        c.r[15] = back;
    });
    const std::string said = stopped([&] { a32_call(m.c, nullptr, 0x2000); });
    CHECK(has(said, "and the host calls the guest once more"));
    CHECK_EQ(m.c.depth, 0u);
}

TEST_MAIN_BEGIN
RUN(goes_on);
RUN(stops);
RUN(with_an_interpreter);
RUN(interrupts_at_the_limit);
RUN(no_room_for_the_host);
TEST_MAIN_END
