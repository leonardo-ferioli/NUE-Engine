// The floating-point mode: the guest's while its code runs, the host's while a host function does, on each way in and out, also when an exception takes it. What the
// processor does is asked of the processor: with a product that is too small to be a normal number, and with a sum that is rounded.
#include "a64/landing/hand.hpp"

#include <cfenv>

using namespace hand;

namespace {

constexpr uint64_t kFlushes = 1 << 24;
volatile float g_small = 0x1p-126f, g_one = 1, g_tiny = 0x1p-24f;
bool flushes() { return g_small * 0.5f == 0; }                              // subnormal results
bool flushes_operands() { volatile float v = 0x1p-140f; return v * 0x1p30f == 0; }
bool rounds_up() { return g_one + g_tiny > 1; }                             // half of the last bit: to even is down
bool guest_mode(bool flush) { return flushes() == flush && flushes_operands() == flush && !rounds_up(); }
bool host_mode(bool up = false) { return !flushes() && !flushes_operands() && rounds_up() == up; }

int g_calls;
void check_host() { CHECK(host_mode()); ++g_calls; }
void check_host_up() { CHECK(host_mode(true)); ++g_calls; }
float half(float v) { return v * 0.5f; }                                    // its argument and its result pass, whatever the guest's mode is
constexpr uint64_t kHost = 0x7F0000000000, kGuest = 0x7100000000;

struct Machine {
    A64Code code;
    Thread thread{code};
    A64Context& c = thread.c;
    Machine() { code.set(kHost, &a64_host<&check_host>), code.set(kHost + 16, &a64_host<&half>); }
};

}  // namespace

TEST_CASE(into_the_host_and_back) {
    Machine m;
    CHECK(host_mode());
    m.code.set(kGuest, [](A64Context& c) {
        CHECK(guest_mode(false));
        a64_go(c, kHost);
        CHECK(guest_mode(false));
        a64_set_fpcr(c, kFlushes);                                          // msr fpcr
        CHECK(guest_mode(true));
        a64_go(c, kHost);
        CHECK(guest_mode(true));
        c.v[0] = 0;
        poke(address(&c.v[0]), 0x1p-126f);
        a64_go(c, kHost + 16);
        CHECK(peek<uint32_t>(address(&c.v[0])) == 0x00400000 && guest_mode(true));
        poke(address(&c.v[0]), 0x00000200u);                                // an argument that is no normal number
        a64_go(c, kHost + 16);
        CHECK_EQ(peek<uint32_t>(address(&c.v[0])), 0x00000100u);
        // Rounding modes of the guest are computed (float.h): the processor stays at nearest.
        a64_set_fpcr(c, kFlushes | 1 << 22);
        CHECK(guest_mode(true) && c.fpcr == (kFlushes | 1 << 22) && c.fp_th_s[0] != c.fp_th_s[0]);
        a64_set_fpcr(c, ~uint64_t(0));
        CHECK_EQ(c.fpcr, 0x07C00000u);                                      // no more bits than the processor has
    });
    g_calls = 0;
    CHECK(a64_start(m.c, kGuest));
    CHECK(g_calls == 2 && host_mode());
}
// The mode of the host's thread is not always the usual one: it comes back for host functions and at the end, whatever the guest did.
TEST_CASE(a_host_with_a_mode_of_its_own) {
    Machine m;
    m.code.set(kHost, &a64_host<&check_host_up>);
    m.code.set(kGuest, [](A64Context& c) {
        CHECK(guest_mode(false));
        a64_go(c, kHost);
        a64_set_fpcr(c, kFlushes);
        a64_go(c, kHost);
        CHECK(guest_mode(true));
    });
    g_calls = 0;
    std::fesetround(FE_UPWARD);
    CHECK(host_mode(true));
    a64_start(m.c, kGuest);
    CHECK(host_mode(true));
    // A context that is prepared here changes nothing here.
    Thread other(m.code);
    CHECK(host_mode(true));
    a64_call(other.c, kGuest);                                              // and without a64_start its host functions get the mode of this moment
    CHECK(host_mode(true));
    std::fesetround(FE_TONEAREST);
    CHECK(g_calls == 4 && host_mode());
}
// What a host function changes and leaves so ends with it.
TEST_CASE(a_host_function_that_forgets) {
    Machine m;
    m.code.set(kHost + 32, &a64_host<+[] { std::fesetround(FE_UPWARD); }>);
    m.code.set(kGuest, [](A64Context& c) {
        a64_go(c, kHost + 32);
        CHECK(guest_mode(false));
        a64_go(c, kHost);
    });
    a64_start(m.c, kGuest);
    CHECK(host_mode());
}
// Guest, host, guest, host: and an exception from the innermost one through all of them.
TEST_CASE(nested) {
    Machine m;
    m.code.set(kGuest, [](A64Context& c) {
        a64_set_fpcr(c, kFlushes);
        a64_go(c, kHost + 48);
        CHECK(guest_mode(false));                                           // the inner one said so: it is the same thread
        a64_set_fpcr(c, kFlushes);
        try { c.x[0] = 1; a64_go(c, kHost + 48); CHECK(false); } catch (const A64Resume&) { CHECK(guest_mode(true)); }       // as a function that waits catches it
        c.x[0] = 1;
        a64_go(c, kHost + 48);
    });
    m.code.set(kGuest + 0x100, [](A64Context& c) {
        CHECK(guest_mode(true));
        a64_go(c, kHost);
        CHECK(guest_mode(true));
        if (c.x[0]) throw A64Resume{5};
        a64_set_fpcr(c, 0);
    });
    m.code.set(kHost + 48, &a64_host<+[](A64Context& c, uint64_t throws) {
        CHECK(host_mode());
        struct Look { ~Look() { CHECK(host_mode()); } } look;               // a destructor of the host's, also on the way of an exception
        a64_call(c, kGuest + 0x100, throws);
        CHECK(host_mode());
    }>);
    m.c.x[0] = 0;
    g_calls = 0;
    CHECK(has(stopped([&] { a64_start(m.c, kGuest); }), "does not run any more"));
    CHECK(g_calls == 3 && host_mode());
}

TEST_MAIN_BEGIN
RUN(into_the_host_and_back);
RUN(a_host_with_a_mode_of_its_own);
RUN(a_host_function_that_forgets);
RUN(nested);
TEST_MAIN_END
