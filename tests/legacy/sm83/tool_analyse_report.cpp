// The analysis written as TOML and read back as a configuration: the program is the same one again. For the guests of guests.hpp, and for one with a table, names that need care and code that only the first
// configuration knew.
#include "analyse_support.hpp"
#include "emit_bench.hpp"
#include "emit_support.hpp"
#include "guests.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

// Writes what was found and gives it back to the tool, behind the ROM's name.
static bool round_trip(const Folder& f, const Analysed& a, Config* config, Analysis* again) {
    if (!write_bytes(f.at("game.gb"), a.config.rom) || !write_analysis(f.at("found.toml"), a.analysis)) return false;
    f.write("again.toml", "[main]\nrom = \"game.gb\"\n" + f.read("found.toml"));
    std::string error;
    if (!read_config(f.at("again.toml"), config, &error)) {
        std::printf("  %s\n%s", error.c_str(), f.read("found.toml").c_str());
        return false;
    }
    Problems problems;
    *again = analyse(*config, problems);
    for (const Problem& p : problems.list()) if (p.text.compare(0, 5, "only ") != 0) { std::printf("  %02X:%04X %s\n", p.where.bank, p.where.address, p.text.c_str()); return false; }
    return true;
}

static bool same_code(const Analysis& a, const Analysis& b) {
    if (a.code.size() != b.code.size() || a.tables.size() != b.tables.size()) return false;
    for (const auto& [where, site] : a.code) if (!b.code.count(where)) return false;
    for (size_t n = 0; n < a.tables.size(); ++n) if (a.tables[n].where != b.tables[n].where || a.tables[n].entries != b.tables[n].entries) return false;
    return true;
}

TEST_CASE(guests) {
    const Folder f("analysis_guests");
    for (const Guest& g : kGuests) {
        Analysed a(g.source);
        a.look();
        Config config;
        Analysis again;
        CHECK(round_trip(f, a, &config, &again));
        const bool same = same_code(a.analysis, again) && a.analysis.unresolved.size() == again.unresolved.size();
        if (!same) std::printf("  guest %s: %zu instructions, %zu again\n%s", g.name, a.analysis.code.size(), again.code.size(), f.read("found.toml").c_str());
        CHECK(same);
    }
}

TEST_CASE(everything) {
    const Folder f("analysis_all");
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LD A,03
LD (2000),A
LDH A,(90)
ADD A,A
LD E,A
LD D,00
LD HL,table
ADD HL,DE
LD A,(HL+)
LD H,(HL)
LD L,A
JP HL
table:
DW one,4100
DB 00,00
one:
INC B
RET
hidden:
INC C
inner:
INC C
RET
@3:4100
LDH A,(91)
CALL C000
RET
)", 4, 0x19);
    const std::string odd = "a \"name\" with \\ and more";
    a.config.entries.push_back({a.at(0, "hidden"), odd, EntryFrom::configured});
    a.config.entries.push_back({a.at(0, "inner"), "Hidden.inner", EntryFrom::symbol});
    a.config.entries.push_back({a.at(0, "table"), "Table", EntryFrom::symbol});
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "table");
    a.expect(0, "one", "016E");
    a.expect(3, "4100", "4106");
    CHECK_EQ(int(a.at(0, "inner").address), 0x016C);
    CHECK(a.exact());

    Config config;
    Analysis again;
    CHECK(round_trip(f, a, &config, &again));
    CHECK(same_code(a.analysis, again));
    CHECK(config.tables.size() == 1 && config.tables[0].where == a.at(0, "table") && config.tables[0].entries == 2 && config.tables[0].target_bank == 3);
    CHECK_EQ(config.entries.size(), size_t(4));                    // the two that the table leads to, and the two with a name; the name of the table is not one of code
    CHECK(again.names.size() == 2 && again.names[a.at(0, "hidden")] == odd && again.names[a.at(0, "inner")] == "Hidden.inner");
    const std::string text = f.read("found.toml");
    CHECK(count(text, "# a table") == 2 && count(text, "# the configuration") == 1);
    CHECK(count(text, "03:4102") == 1);                            // the call to memory
    CHECK(!write_analysis(f.at("no folder/found.toml"), a.analysis));
}

TEST_MAIN_BEGIN
RUN(guests);
RUN(everything);
TEST_MAIN_END
