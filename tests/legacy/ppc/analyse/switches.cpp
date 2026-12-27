// Jump tables: every shape of switches.hpp, with the symbols of the program and without; and jumps that must not be taken for a table.
#include "analyse/look.hpp"
#include "analyse/switches.hpp"

#include <algorithm>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {

Listing listing(Cpu cpu) {
    Listing l(cpu);
    if (cpu == Cpu::Cell) { l.data("toc", {raw(0)}); l.bases("toc"); }
    return l;
}
void add_start(Listing& l, const std::string& callee) { l.function("start", join(enter(l.cpu()), join({bl(callee)}, leave(l.cpu())))); }

std::vector<uint32_t> labels_of(const Listing& l, const Shape& s) {
    const std::string name = s.name;
    std::vector<uint32_t> labels;
    if (name == "row" || name == "open_row") for (uint32_t k = 0; k < s.cases; ++k) labels.push_back(l[name + "row"] + 4 * k);
    else for (uint32_t k = s.first; k < s.cases; ++k) labels.push_back(l[name + std::to_string(k)]);
    if (name == "open_row") labels.push_back(l[name + "0"]);                     // what follows the row might be its last case
    return labels;
}

TEST_CASE(every_shape) {
    for (const Cpu cpu : {Cpu::Gekko, Cpu::Espresso, Cpu::Cell})
        for (const Shape& s : all_shapes())
            for (const bool symbols : {true, false}) {
                if (s.cell && cpu != Cpu::Cell) continue;
                const std::string name = s.name;
                const int before = nue_test::failures();
                Listing l = listing(cpu);
                add_start(l, name);
                s.write(l, name);
                l.gap("behind", {});
                tool::Unit u;
                const std::vector<std::string> notes = analysed(u, l.program("start", symbols));
                CHECK(notes.empty());

                // The function has its cases. Without symbols the default of a switch that has none is a function by itself, which nobody calls.
                std::vector<Expected> functions = {{"start", ""}, {name, s.bounded || symbols ? "" : name + "none"}};
                if (!s.bounded && !symbols) functions.push_back({name + "none", "behind"});
                if (name == "looped") functions.push_back({name + "step", ""});
                if (name == "relative_unknown") functions.push_back({name + "base", ""});
                CHECK_FUNCTIONS(u, l, (functions));

                CHECK_EQ(u.jump_tables.size(), size_t(1));
                if (u.jump_tables.size() == 1) {
                    const auto& [at, table] = *u.jump_tables.begin();
                    std::vector<uint32_t> wanted = labels_of(l, s);
                    if (s.reg == 32) std::sort(wanted.begin(), wanted.end());
                    CHECK(u.insn(at).op == Op::bcctr && table.at == at);
                    CHECK_EQ(table.reg, s.reg);
                    CHECK(table.labels == wanted);
                }
                if (s.cell) for (uint32_t k = 0; k < s.cases; ++k) CHECK(u.insn(l[name + "table"] + 4 * k).op == Op::invalid);         // it lies in the code, and is none
                CHECK(translates(u));
                if (nue_test::failures() != before) std::printf("    of %s on %s, %s symbols\n", s.name, tool::profile(cpu).name, symbols ? "with" : "without");
            }
}

// ---- jumps that nobody can follow: the function is flat, the report says so, and it is no problem
std::vector<Word> table_jump(int base) { return {shapes::times4(0, 3), i(Op::lwzx, 0, base, 0), mtctr(0), bctr()}; }

void check_lost(const Listing& l, const std::string& f, const std::vector<Expected>& functions) {
    for (const bool symbols : {true, false}) {
        tool::Unit u;
        const std::vector<std::string> notes = analysed(u, l.program("start", symbols));
        const int before = nue_test::failures();
        CHECK_EQ(notes.size(), size_t(1));
        if (!notes.empty()) CHECK(notes[0].find(": the function " + hex(l[f]) + " is flat") != std::string::npos);
        CHECK(u.jump_tables.empty());
        CHECK_FUNCTIONS(u, l, (functions));
        CHECK(translates(u));
        if (nue_test::failures() != before) std::printf("    of %s, %s symbols\n", f.c_str(), symbols ? "with" : "without");
    }
}

TEST_CASE(two_tables_for_one_jump) {
    Listing l = listing(Cpu::Gekko);
    add_start(l, "f");
    l.function("f", join(enter(l.cpu()), {shapes::more_than(3, 1), shapes::above("fnone"), high(5, "one"), low(5, 5, "one"), i(Op::cmpi, 0, 0, 4, 0), beq(3), high(5, "two"), low(5, 5, "two")}));
    l.block("go", table_jump(5));
    l.block("f0", {li(3, 1), b("fout")});
    l.block("f1", {li(3, 2), b("fout")});
    l.block("fnone", {li(3, 3)});
    l.block("fout", leave(l.cpu()));
    l.data("one", {address("f0"), address("f1")});
    l.data("two", {address("f1"), address("f0")});
    check_lost(l, "f", {{"start", ""}, {"f", "", true, {"f0", "f1"}}});
}
TEST_CASE(a_table_that_the_loop_loses) {                                        // r4 has the table when the loop begins, and no more after the call in it
    Listing l = listing(Cpu::Gekko);
    add_start(l, "f");
    l.function("f", join(enter(l.cpu()), {i(Op::stw, 31, 0x70, 1), mr(31, 3), high(4, "table"), low(4, 4, "table")}));
    l.block("next", {shapes::more_than(31, 1), shapes::above("fout"), shapes::times4(0, 31), i(Op::lwzx, 0, 4, 0), mtctr(0), bctr()});
    l.block("f0", {li(31, 2), bl("other"), b("next")});
    l.block("f1", {li(31, 0), b("next")});
    l.block("fout", join({i(Op::lwz, 31, 0x70, 1)}, leave(l.cpu())));
    l.function("other", {li(3, 1), blr()});
    l.data("table", {address("f0"), address("f1")});
    check_lost(l, "f", {{"start", ""}, {"f", "", true, {"f0", "f1"}}, {"other", ""}});
}
TEST_CASE(an_entry_that_is_no_code) {
    Listing l = listing(Cpu::Gekko);
    add_start(l, "f");
    l.function("f", join(enter(l.cpu()), join({shapes::more_than(3, 2), shapes::above("fnone"), high(5, "table"), low(5, 5, "table")}, table_jump(5))));
    l.block("f0", {li(3, 1), b("fout")});
    l.block("f1", {li(3, 2), b("fout")});
    l.block("fnone", {li(3, 3)});
    l.block("fout", leave(l.cpu()));
    l.data("table", {address("f0"), address("f1"), raw(0x12345678)});
    check_lost(l, "f", {{"start", ""}, {"f", "", true, {"f0", "f1"}}});
}

// ---- jumps that leave
TEST_CASE(a_pointer_is_a_tail_call) {
    for (const Cpu cpu : {Cpu::Gekko, Cpu::Cell})
        for (const bool symbols : {true, false}) {
            Listing l = listing(cpu);
            l.function("start", join(enter(cpu), join({bl("thunk"), bl("behind_a_frame")}, leave(cpu))));
            l.function("thunk", {i(Op::lwz, 12, 0, 3), i(Op::lwz, 12, 8, 12), mtctr(12), bctr()});            // a virtual function
            std::vector<Word> w = join(enter(cpu), {i(Op::lwz, 12, 0, 3), mtctr(12)});
            const std::vector<Word> end = leave(cpu);
            w.insert(w.end(), end.begin(), end.end() - 1);
            w.push_back(bctr());
            l.function("behind_a_frame", w);
            l.function("after", {li(3, 1), blr()});
            tool::Unit u;
            CHECK(analysed(u, l.program("start", symbols)).empty());
            CHECK(u.jump_tables.empty());
            CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"thunk", ""}, {"behind_a_frame", ""}, {"after", ""}}));
        }
}
TEST_CASE(a_table_of_functions) {
    Listing l = listing(Cpu::Gekko);
    l.function("start", join(enter(l.cpu()), join({bl("apply"), bl("one")}, leave(l.cpu()))));
    l.function("apply", join({shapes::more_than(3, 1), shapes::above("none"), high(5, "table"), low(5, 5, "table")}, table_jump(5)));
    l.block("none", {blr()});
    l.function("one", join(enter(l.cpu()), join({bl("two")}, leave(l.cpu()))));
    l.function("two", {li(3, 2), blr()});
    l.data("table", {address("one"), address("two")});
    for (const bool symbols : {true, false}) {
        tool::Unit u;
        CHECK(analysed(u, l.program("start", symbols)).empty());
        CHECK(u.jump_tables.empty());
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"apply", ""}, {"one", ""}, {"two", ""}}));
        CHECK(translates(u));
    }
}

// ---- jumps into code without a table
TEST_CASE(into_a_run_of_stores) {                                               // the end of memset: 8 - k stores
    for (const bool symbols : {true, false}) {
        Listing l = listing(Cpu::Cell);
        add_start(l, "f");
        l.function("f", {high(12, "run"), shapes::times4(0, 3), low(12, 12, "run"), i(Op::add, 12, 12, 0), mtctr(12), bctr()});
        l.block("run", {i(Op::stw, 4, 0, 5), i(Op::stw, 4, 4, 5), i(Op::stw, 4, 8, 5), i(Op::stw, 4, 12, 5), blr()});
        tool::Unit u;
        CHECK(analysed(u, l.program("start", symbols)).empty());
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"f", ""}}));
        CHECK_EQ(u.jump_tables.size(), size_t(1));
        if (u.jump_tables.empty()) continue;
        const tool::JumpTable& t = u.jump_tables.begin()->second;
        CHECK(t.reg == 32 && t.labels == std::vector<uint32_t>({l["run"], l["run"] + 4, l["run"] + 8, l["run"] + 12, l["run"] + 16}));
        CHECK(translates(u));
    }
}
TEST_CASE(a_switch_in_a_case) {
    Listing l = listing(Cpu::Broadway);
    add_start(l, "f");
    l.function("f", join({shapes::more_than(3, 1), shapes::above("fnone"), high(5, "outer"), low(5, 5, "outer")}, table_jump(5)));
    l.block("f0", {li(3, 1), blr()});
    l.block("f1", {i(Op::rlwinm, 0, 4, 2, 28, 29), high(6, "inner"), low(6, 6, "inner"), i(Op::lwzx, 0, 6, 0), mtctr(0), bctr()});
    for (int k = 0; k < 4; ++k) l.block("g" + std::to_string(k), {li(3, 10 + k), blr()});
    l.block("fnone", {li(3, 3), blr()});
    l.data("outer", {address("f0"), address("f1")});
    l.data("inner", {address("g0"), address("g1"), address("g2"), address("g3")});
    for (const bool symbols : {true, false}) {
        tool::Unit u;
        CHECK(analysed(u, l.program("start", symbols)).empty());
        CHECK_EQ(u.jump_tables.size(), size_t(2));
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"f", ""}}));
        CHECK(translates(u));
    }
}
// The function stands in data and nowhere else, behind the table of its own switch. Its cases look like functions too, and are none.
TEST_CASE(a_switch_that_a_pointer_leads_to) {
    for (const bool frame : {false, true}) {
        Listing l = listing(Cpu::Gekko);
        l.function("start", {blr()});
        l.function("f", join(frame ? enter(l.cpu()) : std::vector<Word>{}, join({shapes::more_than(3, 1), shapes::above("fnone"), high(5, "table"), low(5, 5, "table")}, table_jump(5))));
        const std::vector<Word> end = frame ? leave(l.cpu()) : std::vector<Word>{blr()};
        l.block("f0", join({li(3, 1)}, end));
        l.block("f1", join({li(3, 2)}, end));
        l.block("fnone", join({li(3, 3)}, end));
        l.data("table", {address("f0"), address("f1")});
        l.data("pointer", {address("f")});
        tool::Unit u;
        CHECK(analysed(u, l.program("start", false)).empty());
        CHECK_EQ(u.jump_tables.size(), size_t(1));
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"f", ""}}));
        CHECK(translates(u));
    }
}
// A module that the game links where it finds memory: the numbers of the instructions and of the table are in its relocations, and so is a call that nobody can follow.
TEST_CASE(a_module_without_addresses) {
    enum : uint32_t { kText = 1, kData = 2, kAddr16Lo = 4, kAddr16Ha = 6, kRel24 = 10 };
    Listing l(Cpu::Gekko, 0, 0);
    l.function("prolog", join(enter(l.cpu()), join({bl("f"), raw(0x48000001)}, leave(l.cpu()))));
    l.gap("padding", {raw(0)});
    l.function("f", {shapes::more_than(3, 1), shapes::above("fnone")});
    l.block("address", {i(Op::addis, 5, 0, 0), i(Op::addi, 5, 5, 0)});
    l.block("go", table_jump(5));
    l.block("f0", {li(3, 1), blr()});
    l.block("f1", {li(3, 2), blr()});
    l.block("fnone", {li(3, 3), blr()});
    l.function("pointed", {li(3, 4), blr()});
    l.data("unused", {raw(0)});
    l.data("table", {raw(0), raw(0)});
    l.data("pointer", {raw(0)});
    const Program flat = l.program("prolog", false);
    Program p;
    p.name = "module";
    p.cpu = Cpu::Gekko;
    p.relocatable = true;
    p.sections = {{"", 0, 0, false, false, {}}, flat.sections[0], flat.sections[1]};
    p.functions.push_back({l["prolog"], kText, 0, "prolog"});
    p.targets.push_back({l["prolog"] + 4 * 4, kText, 0, kPpcLinked, kRel24});
    p.targets.push_back({l["address"], kText, l["table"], kData, kAddr16Ha});
    p.targets.push_back({l["address"] + 4, kText, l["table"], kData, kAddr16Lo});
    p.pointers = {{l["table"], kData, l["f0"], kText}, {l["table"] + 4, kData, l["f1"], kText}, {l["pointer"], kData, l["pointed"], kText}};
    tool::Unit u;
    u.program = p;
    u.cpu = &tool::profile(p.cpu);
    std::string error;
    CHECK(tool::place_sections(u, &error));
    const uint32_t text_at = tool::section_place(kText);
    u.linked.insert(text_at + l["prolog"] + 4 * 4);                             // as open_program() does it
    CHECK(tool::analyse(u).empty());
    CHECK_EQ(u.functions.size(), size_t(3));
    for (const char* name : {"prolog", "f", "pointed"}) {
        const tool::Function* f = u.function_at(text_at + l[name]);
        CHECK(f && f->size == l.end(name) - l[name] && !f->flat);
    }
    CHECK_EQ(u.jump_tables.size(), size_t(1));
    if (!u.jump_tables.empty()) {
        const tool::JumpTable& t = u.jump_tables.begin()->second;
        CHECK(t.reg == 3 && t.labels == std::vector<uint32_t>({text_at + l["f0"], text_at + l["f1"]}));
    }
    CHECK(translates(u));
}
TEST_CASE(what_the_configuration_says) {                                        // a table that nobody could find, given by hand, counts for the extent of the function too
    Listing l = listing(Cpu::Gekko);
    add_start(l, "f");
    l.function("f", {mtctr(4), bctr()});
    l.block("f0", {li(3, 1), blr()});
    l.block("f1", {li(3, 2), blr()});
    tool::Unit u;
    u.options.jump_tables[l["f"] + 4] = {l["f"] + 4, 3, {l["f0"], l["f1"]}};
    CHECK(analysed(u, l.program("start", false)).empty());
    CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"f", ""}}));
    CHECK(u.jump_tables.size() == 1 && u.jump_tables.begin()->second.reg == 3);
    CHECK(translates(u));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_shape);
RUN(two_tables_for_one_jump);
RUN(a_table_that_the_loop_loses);
RUN(an_entry_that_is_no_code);
RUN(a_pointer_is_a_tail_call);
RUN(a_table_of_functions);
RUN(into_a_run_of_stores);
RUN(a_switch_in_a_case);
RUN(a_switch_that_a_pointer_leads_to);
RUN(a_module_without_addresses);
RUN(what_the_configuration_says);
TEST_MAIN_END
