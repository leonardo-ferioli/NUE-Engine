// Which functions a 64-bit module has: src/legacy/arm/a64/analyse. Small modules, and the exact list for each. Switches, returns and unwind tables have files of their own.
#include "a64/switches/analysis.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>

using namespace a64_test;

// Calls, tail calls, a function that goes on into the next one, one that is only a branch.
TEST_CASE(what_code_leads_to) {
    Guest g;
    g.label("f");
    g.stp_pre(29, 30, 31, -16);
    g.bl("called");
    g.cbz(0, "tail");
    g.ldp_post(29, 30, 31, 16);
    g.ret();
    g.label("tail");
    g.ldp_post(29, 30, 31, 16);
    g.b("next");
    g.label("called");
    g.movz(0, 1);                                                           // and on into the function behind it
    g.label("behind");
    g.add(0, 0, 1);
    g.ret();
    g.align(16);
    g.label("next");
    g.b("called");
    g.nop();
    g.word(0);
    g.label("user");
    g.b("behind");
    const Found r = analysed(g.program({{"f", ""}, {"user", ""}}));
    CHECK(r.clean());
    CHECK(same(r.starts(), places(g, {"f", "called", "behind", "next", "user"})));
    CHECK_EQ(r.size(g.offset("f")), g.offset("called") - g.offset("f"));
    CHECK_EQ(r.size(g.offset("called")), 12u);
    CHECK_EQ(r.size(g.offset("behind")), 8u);
    CHECK(r.has(g.offset("behind")) && r.at(g.offset("behind"))->part);     // nothing calls it, so it is no border for the function around it
    CHECK_EQ(r.size(g.offset("next")), 4u);
    const std::string name = fmt::format("test_{:X}", g.offset("next"));
    if (r.has(g.offset("next"))) CHECK_STR(r.at(g.offset("next"))->name.c_str(), name.c_str());
    for (const auto& [o, f] : r.analysis.functions) CHECK(!f.guess);
}
// The same with sizes: whoever goes into the middle of a function gets the rest of it.
TEST_CASE(into_the_middle) {
    Guest g;
    g.label("f");
    g.cbz(0, "zero");
    g.label("loop");
    g.subs(0, 0, 1);
    g.b_cond("loop", NE);
    g.label("zero");
    g.ret();
    g.label("g");
    g.movz(0, 5);
    g.b("loop");
    g.label("h");
    g.bl("zero");
    g.label("end");
    const Found r = analysed(g.program({{"f", "g"}, {"g", "h"}, {"h", "end"}}));
    CHECK(r.clean());
    CHECK(same(r.starts(), places(g, {"f", "loop", "zero", "g", "h"})));
    CHECK(!r.at(g.offset("f"))->part);
    CHECK(r.has(g.offset("loop")) && r.at(g.offset("loop"))->part);
    CHECK_EQ(r.size(g.offset("f")), g.offset("g") - g.offset("f"));
    CHECK_EQ(r.size(g.offset("loop")), g.offset("zero") - g.offset("loop"));               // up to the next part
    CHECK_EQ(r.size(g.offset("zero")), 4u);
    CHECK(same(r.at(g.offset("f"))->labels, places(g, {"loop", "zero"})));
}
// Functions that nothing calls: between others, behind the last one, in a row of pointers.
TEST_CASE(gaps) {
    Guest g;
    g.label("f");
    g.ret();
    g.align(16);
    g.label("alone");
    g.stp_pre(29, 30, 31, -16);
    g.bl("helper");
    g.ldp_post(29, 30, 31, 16);
    g.ret();
    g.label("leaf");
    g.movz(0, 7);
    g.ret();
    g.word(0xD4200000);                                                     // brk #0, nop, 0: what linkers fill with
    g.nop();
    g.word(0);
    g.label("text");                                                        // data in the middle of code
    for (const uint32_t v : {0x6C6C6568u, 0x77202C6Fu, 0x646C726Fu, 0x0000000Au}) g.word(v);
    g.label("helper");
    g.b("f");
    g.label("last");
    g.movz(0, 8);
    g.ret();
    g.word(0x12345678);
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(same(r.starts(), places(g, {"f", "alone", "leaf", "helper", "last"})));
    for (const char* const n : {"alone", "leaf", "helper", "last"}) CHECK(r.has(g.offset(n)) && r.at(g.offset(n))->guess);
    CHECK(r.note("places with something that is no function"));
}
TEST_CASE(pointers) {
    Guest g;
    g.label("f");
    g.adr(0, "by address");
    g.adrp(1, "by page");
    g.add_page(1, 1, "by page");
    g.adr(2, "number");
    g.ldr_lit(3, "number");
    g.ret();
    g.label("number");
    g.word(0xD65F03C0);                                                     // a literal that looks like a return
    g.word(0);
    g.label("by address");
    g.movz(0, 1);
    g.ret();
    g.label("by page");
    g.movz(0, 2);
    g.ret();
    g.label("method");
    g.ldr(0, 0, 8);
    g.b("inner");
    g.label("inner");
    g.label("data");                                                        // a pointer to words that are none
    g.word(0xFFFFFFFF);
    g.label("behind the data");
    g.ret();
    g.label("wrong");                                                       // decodes, and then does not
    g.movz(0, 3);
    g.word(0xFFFFFFFE);
    g.pointers("table", {"method", "data", "wrong", "f"});
    Program p = g.program({{"f", ""}});
    p.pointers.push_back({kData, 0});                                       // the module's own beginning
    p.pointers.push_back({kData + 8, kRodata});
    const Found r = analysed(p);
    CHECK(r.clean());
    // "method" leaves for a place that is no code, so it is none either.
    CHECK(same(r.starts(), places(g, {"f", "by address", "by page", "behind the data"})));
    CHECK_EQ(r.analysis.constants.count(g.offset("number")), size_t(1));
    CHECK(!r.at(g.offset("f"))->guess);
    CHECK(r.note("pointers name places that are no code"));
}
TEST_CASE(imports) {
    Guest g;
    g.label("f");
    g.stp_pre(29, 30, 31, -16);
    g.bl("stub");
    g.ldp_post(29, 30, 31, 16);
    g.b("stub 2");
    g.imported("slot", "malloc");
    g.imported("slot 2", "free");
    g.imported("slot 3", "abort");
    g.stub("stub", "slot");
    g.stub("stub 2", "slot 2");
    g.stub("stub 3", "slot 3");                                             // nothing uses it
    g.label("marked");                                                      // with a landing mark in front, as for branch protection
    g.word(0xD503245F);
    g.stub("behind the mark", "slot");
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(same(r.starts(), places(g, {"f", "stub", "stub 2", "stub 3", "marked"})));
    CHECK_EQ(r.analysis.stubs.size(), size_t(3));
    for (const auto& [name, what] : {std::pair("stub", "malloc"), std::pair("stub 2", "free"), std::pair("stub 3", "abort")}) {
        const auto s = r.analysis.stubs.find(g.offset(name));
        CHECK(s != r.analysis.stubs.end());
        if (s != r.analysis.stubs.end()) CHECK_STR(s->second.c_str(), what);
        CHECK_EQ(r.size(g.offset(name)), 16u);
    }
    CHECK_EQ(r.size(g.offset("marked")), 20u);
}
// What the options say, and what the loader's guesses are worth.
TEST_CASE(told) {
    Guest g;
    g.label("f");
    g.ret();
    g.label("words");                                                       // decodes, ends in a return, and is data
    g.movz(0, 1);
    g.ret();
    g.label("words end");
    g.label("entry");
    g.word(0xFFFFFFFF);
    g.label("long");
    g.ret();
    g.word(0xFFFFFFFF);
    g.label("long end");
    Program p = g.program({{"f", ""}});
    p.functions.push_back({g.offset("words end") + 0, 0, "", true});        // a guess of the loader, and wrong
    Options o;
    o.data[g.offset("words")] = 8;
    o.functions[g.offset("long")] = 8;
    o.entries = {g.offset("f"), 0x70000};
    Found r = analysed(p, o);
    CHECK(same(r.starts(), places(g, {"f", "long"})));
    CHECK_EQ(r.size(g.offset("long")), 8u);
    CHECK(r.problem("entries: there is no code at 70000"));
    CHECK_EQ(r.unit.problems.size(), size_t(1));

    p.data.push_back({g.offset("long"), 4, "said the loader"});             // code that runs into data
    p.functions.push_back({g.offset("long"), 0, "gone", false});
    r = analysed(p);
    CHECK(!r.has(g.offset("long")));
    CHECK(r.note("the program names a function gone"));
}
TEST_CASE(code_that_runs_into_data) {
    Guest g;
    g.label("f");
    g.movz(0, 1);
    g.label("data");
    g.word(0xD503201F);
    g.ret();
    Program p = g.program({{"f", ""}});
    p.data.push_back({g.offset("data"), 4, ""});
    const Found r = analysed(p);
    CHECK(r.problem(fmt::format("the code goes on at {:X}, which the loader or [[data]] calls data", g.offset("data"))));
}
TEST_CASE(nothing) {
    Program p;
    CHECK(analysed(p).analysis.functions.empty());
    p.segments.push_back({".text", 0, 0x1000, true, false, {1, 2, 3}, kNowhere});
    p.entry = 0;
    CHECK(analysed(p).analysis.functions.empty());
    p.segments[0].bytes = {0xC0, 0x03, 0x5F, 0xD6, 1};
    const Found r = analysed(p);
    CHECK_EQ(r.analysis.functions.size(), size_t(1));
    CHECK_EQ(r.size(0), 4u);
}

// ---- what is written for people
static std::string text_of(const std::filesystem::path& file) { std::ifstream in(file, std::ios::binary); return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}; }
TEST_CASE(the_report) {
    Guest g;
    g.label("f");
    g.bl("g");
    g.label("g");
    g.ret();
    Options o;
    o.out = std::filesystem::temp_directory_path() / "nue_a64_analysis_report";
    std::filesystem::remove_all(o.out);
    const Found r = analysed(g.program({{"f", "g"}}), o);
    CHECK(r.unit.notes.size() >= 2 && r.unit.notes[0].rfind("test: 2 functions with 2 instructions", 0) == 0);
    const std::string text = text_of(o.out / "test.analysis.txt");
    CHECK(text.find(fmt::format("test_{:X} {:X}..{:X} 1 f", g.offset("f"), g.offset("f"), g.offset("g"))) != std::string::npos);
    const auto when = std::filesystem::last_write_time(o.out / "test.analysis.txt");
    analysed(g.program({{"f", "g"}}), o);
    CHECK(std::filesystem::last_write_time(o.out / "test.analysis.txt") == when);          // the same again: the file stays
    std::filesystem::remove_all(o.out);
}

TEST_MAIN_BEGIN
RUN(what_code_leads_to);
RUN(into_the_middle);
RUN(gaps);
RUN(pointers);
RUN(imports);
RUN(told);
RUN(code_that_runs_into_data);
RUN(nothing);
RUN(the_report);
TEST_MAIN_END
