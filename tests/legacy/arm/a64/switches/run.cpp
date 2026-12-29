// Every form of a switch, recompiled without help but for the first, and run: each case, the numbers around them, and numbers that are far outside.
#include "a64/switches/forms.hpp"
#include "a64/switches/machine.hpp"
#include "guest.h"
#include "nue_test.h"

using namespace a64_test;

static uint64_t pointer(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }

int main() {
    Forms g;
    const Program p = g.made();
    CHECK_EQ(guest_module.code_hash, code_hash(p));
    Machine m(p, guest_module);
    for (const Form& f : g.forms) {
        std::printf("%s\n", f.name.c_str());
        for (uint64_t n : {uint64_t(0), uint64_t(1), uint64_t(f.first), uint64_t(f.first - 1u), uint64_t(f.first + f.count), uint64_t(1000), uint64_t(0x7FFFFFFF), uint64_t(0x80000000), uint64_t(0xFFFFFFFF),
                           uint64_t(0x100000001)}) {                        // only the low half of x0 counts
            const uint32_t k = uint32_t(n) - f.first;
            CHECK_EQ(m.call(g.offset(f.name), n), uint64_t(k < f.count ? 100 + k : 0));
            CHECK(!m.stopped);
        }
        for (uint32_t k = 0; k < f.count; ++k) CHECK_EQ(m.call(g.offset(f.name), uint64_t(f.first + k)), uint64_t(100 + k));
    }
    for (uint32_t n = 0; n < 9; ++n) for (uint32_t on = 0; on < 2; ++on) CHECK_EQ(m.call(g.offset("both"), n, on), uint64_t(on && n < 6 ? 100 + n : 0));

    // the one that options.toml explains
    const uint8_t table[] = {4, 0, 2, 6};
    const uint8_t* const at = table;
    CHECK_EQ(m.call(g.offset("told"), pointer(&at), uint64_t(0)), 102u);
    CHECK_EQ(m.call(g.offset("told"), pointer(&at), uint64_t(1)), 100u);
    CHECK_EQ(m.call(g.offset("told"), pointer(&at), uint64_t(2)), 101u);
    m.call(g.offset("told"), pointer(&at), uint64_t(3));                    // a place that is not in the list: the guest stops, and says where
    CHECK(m.stopped && m.stopped->why == A64Stop::SwitchMiss && m.stopped->address == m.base + 0x18);

    const uint8_t program[] = {0, 1, 0, 2, 3, 0, 1, 4}, bad[] = {0, 5, 4};  // ((0 + 1) * 2 + 1) * 3, one skipped, * 2
    CHECK_EQ(m.call(g.offset("run"), pointer(program)), 18u);
    CHECK_EQ(m.call(g.offset("run"), pointer(bad)), 9999u);
    const uint8_t threaded[] = {0, 0, 1, 0, 1, 2};
    CHECK_EQ(m.call(g.offset("threaded"), pointer(threaded)), 10u);
    CHECK_EQ(m.call(g.offset("choose"), uint64_t(0), uint64_t(5)), 15u);
    CHECK_EQ(m.call(g.offset("choose"), uint64_t(1), uint64_t(5)), 4u);
    CHECK_EQ(m.c.x[31], m.stack);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
