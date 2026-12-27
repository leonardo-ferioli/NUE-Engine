#include "guest.h"

#include "flow/machine.hpp"
#include "nue_test.h"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;

void stops(const char* name, PPCStop why, uint32_t offset, const char* what, uint64_t r4 = 0) {
    Machine& m = *g_machine;
    bool stopped = false;
    try { m.run(name, 0, r4); } catch (const Stopped& s) {
        stopped = true;
        CHECK(s.why == why);
        CHECK_EQ(s.address, m.at(name) + offset);
        CHECK_STR(s.what.c_str(), what);
    }
    if (!stopped) std::printf("  %s did not stop\n", name);
    CHECK(stopped);
}
TEST_CASE(all) {
    Machine& m = *g_machine;
    CHECK_EQ(m.run("fine"), 5u);
    CHECK_EQ(m.run("word", 0, 0), 1u);
    stops("word", PPCStop::Unimplemented, 12, "no instruction: 0x00000001", 1);
    stops("wide", PPCStop::Unimplemented, 0, "no instruction of gekko: ld r3, 8(r4)");
    stops("away", PPCStop::UnresolvedBranch, 0, "to 80007000");
    stops("call_away", PPCStop::UnresolvedBranch, 4, "to 80007000");
    stops("counted", PPCStop::Unimplemented, 0, "bcctr 16, 0");
    stops("last", PPCStop::UnresolvedBranch, 4, "the code goes on past its last function");
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "program", guest_module));
    if (nue_test::failures()) return 1;
    RUN(all);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
