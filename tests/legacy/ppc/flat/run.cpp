#include "guest.h"

#include "flow/machine.hpp"
#include "nue_test.h"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;

TEST_CASE(jumps_inside) {
    Machine& m = *g_machine;
    CHECK_EQ(m.run("wander"), 1111u);
    CHECK_EQ(m.run("mixed", 1, m.at("add5")), 13u);
    for (uint32_t k = 0; k < 3; ++k) CHECK_EQ(m.run("pick", k, 0x80010000), 11 * (k + 1));
    CHECK_EQ(m.run("triangle", 4), 10u);
    CHECK_EQ(m.run("triangle", 5000), 5000u * 5001 / 2);
    CHECK_EQ(m.ctx.r1.u32, kStackTop - 0x100);
}
TEST_CASE(jumps_away) {
    Machine& m = *g_machine;
    CHECK_EQ(m.run("away", 10, m.at("finish")), 15u);
    CHECK_EQ(m.run("loopback"), 1111u);
    // LR leads nowhere: the program stops with the address, it does not pass for a return
    bool stopped = false;
    try { m.run("away", 10, 0x80007000); } catch (const Stopped& s) { stopped = s.why == PPCStop::IndirectMiss && s.address == 0x80007000; }
    CHECK(stopped);
}
TEST_CASE(entries) {
    Machine& m = *g_machine;
    const uint32_t doors = m.at("doors");
    CHECK_EQ(m.run(doors), 111u);
    CHECK_EQ(m.run(doors + 4, 1000), 1110u);                                    // through the table: options.toml says so
    CHECK_EQ(m.run("front"), 111u);                                             // by name, after somebody came in at the side
    CHECK_EQ(m.run(doors + 8, 1000), 1100u);                                    // and because `sneak` goes there
    CHECK_EQ(m.run("sneak"), 105u);
    CHECK_EQ(m.run("front"), 111u);
    CHECK(m.table.find(doors + 12) == m.table.miss());
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "program", guest_module));
    if (nue_test::failures()) return 1;
    RUN(jumps_inside);
    RUN(jumps_away);
    RUN(entries);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
