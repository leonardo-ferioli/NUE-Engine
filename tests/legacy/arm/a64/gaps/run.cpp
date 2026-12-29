// Functions that nobody told the recompiler about, called: what it did not find would stop the guest with NoFunction.
#include "a64/gaps/hidden.hpp"
#include "a64/switches/machine.hpp"
#include "guest.h"
#include "nue_test.h"

using namespace a64_test;

int main() {
    Hidden g;
    const Program p = g.made();
    CHECK_EQ(guest_module.code_hash, code_hash(p));
    Machine m(p, guest_module);
    const auto start = [&](uint64_t which, uint64_t x) {
        const uint64_t r = m.call(g.offset("start"), which, x);
        if (m.stopped) std::printf("  method %d stopped at %llX: %s\n", int(which), static_cast<unsigned long long>(m.stopped->address - m.base), a64_stop_name(m.stopped->why));
        return r;
    };
    CHECK_EQ(start(0, 5), 16u);
    CHECK_EQ(start(1, 5), 11u);
    CHECK_EQ(start(2, 4), 11u);                                             // 1 + 2 + 3 + 4
    CHECK_EQ(start(3, 4), 111u);
    CHECK_EQ(start(4, 5), 26u);
    for (const uint64_t deep : {uint64_t(0), uint64_t(1), uint64_t(40)}) CHECK_EQ(start(5, deep), 1002u);       // the innermost one leaves, with 0 + 1
    CHECK_EQ(start(6, 8), 9u);
    m.call(g.offset("start"), uint64_t(6), uint64_t(0));
    CHECK(m.stopped && m.stopped->why == A64Stop::Breakpoint);
    CHECK_EQ(m.c.x[0], 99u);
    CHECK_EQ(start(7, 0), 1236u);
    CHECK_EQ(start(8, 1), 10u);
    CHECK_EQ(start(9, 1), 5u);
    CHECK_EQ(m.call(g.offset("nobody"), uint64_t(21)), 43u);
    CHECK_EQ(m.c.x[31], m.stack);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
