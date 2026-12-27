// Runs the program of make.hpp. It was recompiled without a symbol and without a line of configuration: that it links says that no branch was left without a target, and
// the numbers say that every switch goes where the guest's would.
#include "guest.h"

#include "analyse/make.hpp"
#include "flow/machine.hpp"
#include "nue_test.h"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;
const Listing& listing() { static const Listing l = whole_program(guest_module.cpu); return l; }
uint32_t call(uint32_t which, uint32_t k) { return g_machine->run(listing()["main"], which, k); }

TEST_CASE(every_switch) {
    const std::vector<const Shape*> list = shapes_for(guest_module.cpu);
    for (uint32_t which = 0; which < list.size(); ++which) {
        const Shape& s = *list[which];
        const std::string name = s.name;
        const int before = nue_test::failures();
        for (uint32_t k = 0; k < 24; ++k) {
            if (name == "looped" && k == 0) continue;                           // below
            if (name == "open_row" && k >= s.cases) break;                      // the guest itself would run into nothing
            const uint32_t is = name == "masked" ? k & 7 : k;
            CHECK_EQ(call(which, k), is >= s.first && is < s.cases ? 100 + 10 * is : 999u);
        }
        if (s.bounded) for (const uint32_t k : {0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu}) CHECK_EQ(call(which, k), 999u);
        CHECK_EQ(g_machine->ctx.r1.u32, kStackTop - 0x100);
        if (nue_test::failures() != before) std::printf("    of %s\n", s.name);
    }
}
TEST_CASE(an_entry_that_is_zero) {                                              // the guest would jump to address 0. Here it stops, and says where
    const std::vector<const Shape*> list = shapes_for(guest_module.cpu);
    for (uint32_t which = 0; which < list.size(); ++which) {
        if (std::string(list[which]->name) != "looped") continue;
        bool stopped = false;
        try { call(which, 0); } catch (const Stopped& s) { stopped = s.why == PPCStop::SwitchMiss; }
        CHECK(stopped);
    }
}
TEST_CASE(other_functions) {
    const uint32_t first = uint32_t(shapes_for(guest_module.cpu).size());
    for (const uint32_t which : {kChosen, kFramed}) {
        CHECK_EQ(call(first + which, 0), 100u + 2 * 110);
        CHECK_EQ(call(first + which, 1), 110u + 2 * 100);
        CHECK_EQ(call(first + which, 2), 999u * 3);
    }
    for (uint32_t k = 0; k <= 8; ++k) CHECK_EQ(call(first + kLanding, k), 8 - k);
    CHECK_EQ(call(first + kHidden, 5), 12u);
    g_machine->ctx.r29.u64 = 0x1029;
    g_machine->ctx.r31.u64 = 0x1031;
    CHECK_EQ(call(first + kSaved, 5), 8u);
    CHECK(g_machine->ctx.r29.u32 == 0x1029 && g_machine->ctx.r31.u32 == 0x1031);
    CHECK_EQ(call(first + kTail, 5), 11u);
    CHECK_EQ(call(first + kOthers, 5), 0xFFFFFFFFu);
    CHECK_EQ(g_machine->ctx.r1.u32, kStackTop - 0x100);
}
TEST_CASE(what_has_a_place_in_the_table) {
    const Listing& l = listing();
    const auto known = [&](uint32_t address) { return g_machine->table.find(address) != g_machine->table.miss(); };
    for (const std::string& f : l.functions()) if (!known(l[f])) { std::printf("  nobody found %s\n", f.c_str()); CHECK(false); }
    for (const char* numbers : {"numbers", "more_numbers", "absolutepadding"}) CHECK(!known(l[numbers]));
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "program", guest_module));
    if (nue_test::failures()) return 1;
    CHECK(machine.program.functions.empty());
    machine.ctx.r2.u64 = machine.program.r2;
    RUN(every_switch);
    RUN(an_entry_that_is_zero);
    RUN(other_functions);
    RUN(what_has_a_place_in_the_table);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
