// The nineteen guests of guests.hpp, without a word about them in the configuration: which instructions they have, which tables, and which places nobody can know. Counted by hand from their sources.
#include "analyse_support.hpp"
#include "guests.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

struct Range { uint16_t bank; const char *from, *to; };
struct Expected { const char* name; std::vector<Range> code; std::vector<Range> tables; Analysed::Places open; };          // tables: `to` is the number of entries

static const std::vector<Expected> kExpected = {
    {"multiply", {{0, "0150", "016F"}}, {}, {}},
    {"bcd", {{0, "0150", "016A"}}, {}, {}},
    {"far_call", {{0, "0150", "017B"}, {2, "4000", "400C"}, {3, "4000", "4005"}}, {}, {}},
    {"table", {{0, "0028", "0032"}, {0, "0150", "0156"}, {0, "one", "0168"}}, {{0, "0156", "3"}}, {}},
    {"inline_arguments", {{0, "0150", "0156"}, {0, "0159", "0165"}}, {}, {}},
    // Behind the RET that is a jump, and behind the call of the routine that drops its return address, nothing runs.
    {"push_ret", {{0, "0150", "0158"}, {0, "there", "0164"}, {0, "inner", "016C"}}, {}, {}},
    {"patched_operand", {{0, "0150", "0170"}}, {}, {{0, "0163"}, {0, "016B"}}},
    {"oam_dma_routine", {{0, "0150", "0165"}}, {}, {{0, "0160"}}},
    {"own_bank_switch", {{0, "0150", "0159"}, {1, "4000", "4003"}, {2, "4003", "4008"}}, {}, {}},
    {"overlap", {{0, "0150", "015D"}, {0, "first", "0161"}, {0, "second", "015F"}}, {}, {}},
    {"straddle", {{0, "0150", "0158"}, {0, "3FFE", "3FFF"}, {3, "4001", "4003"}}, {}, {}},
    {"stack_as_data", {{0, "0150", "0166"}}, {}, {}},
    {"ei_di", {{0, "0040", "0042"}, {0, "0150", "0165"}}, {}, {}},
    {"halt", {{0, "0050", "0052"}, {0, "0150", "015D"}}, {}, {}},
    {"halt_no_ime", {{0, "0050", "0052"}, {0, "0150", "015A"}}, {}, {}},
    // The second HALT does not sleep, and the LD C,41 behind it is read as LD C,0E and then the 41, which is LD B,C.
    {"halt_bug", {{0, "0150", "015F"}, {0, "015C", "015D"}}, {}, {}},
    {"priority", {{0, "0048", "004C"}, {0, "0058", "005D"}, {0, "0150", "0160"}}, {}, {}},
    {"request_by_hand", {{0, "0058", "005B"}, {0, "0150", "0163"}}, {}, {}},
    {"ei_halt", {{0, "0040", "0042"}, {0, "0150", "0161"}}, {}, {}},
};

TEST_CASE(guests) {
    CHECK_EQ(kExpected.size(), sizeof kGuests / sizeof kGuests[0]);
    for (const Guest& g : kGuests) {
        const Expected* e = nullptr;
        for (const Expected& x : kExpected) if (std::string(x.name) == g.name) e = &x;
        CHECK(e != nullptr);
        if (!e) continue;
        const int before = nue_test::failures();
        Analysed a(g.source);
        a.look();
        a.expect(0, "0100", "0103");
        for (const Range& r : e->code) a.expect(r.bank, r.from, r.to);
        CHECK(a.exact());
        CHECK_EQ(a.analysis.tables.size(), e->tables.size());
        for (const Range& r : e->tables) CHECK(a.table(r.bank, r.from, unsigned(std::atoi(r.to))));
        CHECK(a.open(e->open));
        CHECK_EQ(a.problems_but_length(), 0u);
        if (nue_test::failures() != before) std::printf("  guest %s\n", g.name);
    }
}

TEST_CASE(how) {
    for (const Guest& g : kGuests) {
        Analysed a(g.source);
        a.look();
        const std::string name = g.name;
        CHECK(a.found(0, "0100", Found::entry));
        CHECK(a.found(0, "main", Found::jump));
        CHECK(a.analysis.entries.count(at(0, 0x0100)) && a.analysis.entries.count(a.at(0, "main")));
        if (name == "multiply") CHECK(a.found(0, "mul", Found::call));
        if (name == "far_call") CHECK(a.found(2, "4000", Found::far_call) && a.found(3, "4000", Found::far_call));
        if (name == "far_call") CHECK(a.found(0, "0162", Found::jump) && !a.analysis.entries.count(at(0, 0x0162)));          // behind the call: the same line as before it
        if (name == "table") CHECK(a.found(0, "one", Found::table) && a.found(0, "three", Found::table) && a.analysis.tables.size() == 1 && a.analysis.tables[0].plain);
        if (name == "inline_arguments") CHECK(a.found(0, "0159", Found::inline_arguments) && a.analysis.entries.count(at(0, 0x0159)));
        if (name == "push_ret") CHECK(a.found(0, "there", Found::pointer));
        if (name == "priority") CHECK(a.found(0, "0058", Found::entry));
    }
}

TEST_MAIN_BEGIN
RUN(guests);
RUN(how);
TEST_MAIN_END
