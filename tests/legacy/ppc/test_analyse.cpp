// Where the analysis finds functions, and where it says that they end. Jump tables: analyse/switches.cpp. What is constant: analyse/constants.cpp. A whole program that
// is recompiled without a symbol and run: analyse/run.cpp.
#include "analyse/look.hpp"

#include <algorithm>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr Cpu kBoth[] = {Cpu::Gekko, Cpu::Cell};

TEST_CASE(what_the_code_leads_to) {
    for (const Cpu cpu : kBoth) {
        Listing l(cpu);
        l.function("start", join(enter(cpu), join({bl("count"), bl("leaf")}, leave(cpu))));
        l.function("count", {mtctr(3), li(3, 0), b("condition")});              // a loop that is entered at its end
        l.block("body", {i(Op::addi, 3, 3, 1)});
        l.block("condition", {i(Op::cmpi, 0, 0, 3, 100), i(Op::bclr, {12, 1}), bc(16, 0, "body"), i(Op::cmpi, 0, 0, 3, 0), beq(2), blr(), li(3, 1), blr()});
        l.gap("padding", {raw(0), raw(0)});
        l.function("leaf", {i(Op::cmpi, 0, 0, 3, 0), bc(12, 2, "zero"), li(3, 1), b("both")});
        l.block("zero", {li(3, 2)});
        l.block("both", {i(Op::addi, 3, 3, 1), blr()});
        for (const bool symbols : {true, false}) {
            tool::Unit u;
            CHECK(analysed(u, l.program("start", symbols)).empty());
            CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"count", ""}, {"leaf", ""}}));
            CHECK(translates(u));
        }
    }
}

// Numbers between functions: some are no instruction, some look like one, the last like a call into the middle of a function.
TEST_CASE(data_between_functions) {
    for (const Cpu cpu : kBoth) {
        Listing l(cpu);
        l.function("start", join(enter(cpu), join({bl("middle")}, leave(cpu))));
        l.gap("numbers", {raw(0x3F800000), raw(0x40490FDB), raw(0), raw(7), raw(0x3F000000), raw(0x41200000), raw(0xC0000000), raw(0x48000001 | 3 * 4)});
        l.function("middle", {i(Op::cmpi, 0, 0, 3, 0), beq(2), li(3, 1), blr()});
        l.gap("text", {raw(0x48656C6C), raw(0x6F2C2077), raw(0x6F726C64), raw(0)});                                     // "Hello, world"
        for (const bool symbols : {true, false}) {
            tool::Unit u;
            CHECK(analysed(u, l.program("start", symbols)).empty());
            CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"middle", ""}}));
            CHECK(translates(u));
        }
    }
}

// Functions that no instruction calls: the address of one stands in data, the address of another is made by two instructions, one has a prologue, one is just there.
TEST_CASE(functions_that_nobody_calls) {
    for (const Cpu cpu : kBoth) {
        const bool wide = cpu == Cpu::Cell;
        Listing l(cpu);
        l.data("toc", {raw(0)});
        if (wide) l.bases("toc");
        l.function("start", join(enter(cpu), join({high(3, "told"), low(3, 3, "told"), bl("take")}, leave(cpu))));
        l.function("take", {i(Op::stw, 3, 0, 4), blr()});
        l.gap("first", {raw(3)});
        l.function("told", join(enter(cpu), leave(cpu)));
        l.function("pointed", {i(Op::lwz, 3, 4, 3), blr()});
        l.gap("second", {raw(0), raw(0)});
        l.function("framed", join(enter(cpu), join({bl("deep")}, leave(cpu))));
        l.function("deep", {li(3, 5), blr()});
        l.function("alone", {i(Op::add, 3, 3, 4), blr()});
        l.data("vtable", {raw(0), address("pointed"), wide ? address("toc") : raw(0)});                                  // on the Cell a descriptor: the code, and its TOC
        l.data("middle_of_one", {raw(l["start"] + 8), raw(l["pointed"] + 4)});                                           // not where a function can begin
        tool::Unit u;
        CHECK(analysed(u, l.program("start", false)).empty());
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"take", ""}, {"told", ""}, {"pointed", ""}, {"framed", ""}, {"deep", ""}, {"alone", ""}}));
        CHECK(translates(u));
    }
}

// Words that a relocation says are pointers. The ones of a table that was read are its labels, the rest are functions or, with a note, nothing.
TEST_CASE(relocated_pointers) {
    Listing l(Cpu::Espresso, 0x02000000, 0x10000000);
    l.function("start", {i(Op::cmpli, 0, 0, 3, 1), bc(12, 1, "none"), high(4, "table"), i(Op::rlwinm, 0, 3, 2, 0, 29), low(4, 4, "table"), i(Op::lwzx, 0, 4, 0), mtctr(0), bctr()});
    l.block("zero", {li(3, 0), blr()});
    l.block("one", {li(3, 1), blr()});
    l.block("none", {li(3, 2), blr()});
    l.gap("constant", {raw(0x3F800000), raw(1)});
    l.function("method", {i(Op::lwz, 3, 0, 3), blr()});
    l.data("table", {address("zero"), address("one")});
    l.data("vtable", {address("method"), address("constant")});
    Program p = l.program("start", false);
    for (const auto& [at, to] : std::vector<std::pair<std::string, std::string>>{{"table", "zero"}, {"vtable", "method"}}) p.pointers.push_back({l[at], kPpcAbsolute, l[to], kPpcAbsolute});
    p.pointers.push_back({l["table"] + 4, kPpcAbsolute, l["one"], kPpcAbsolute});
    p.pointers.push_back({l["vtable"] + 4, kPpcAbsolute, l["constant"], kPpcAbsolute});
    tool::Unit u;
    const std::vector<std::string> notes = analysed(u, p);
    CHECK_EQ(notes.size(), size_t(1));
    CHECK(!notes.empty() && notes[0] == hex(l["constant"]) + ": a pointer leads here, and there is no function");
    CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"method", ""}}));
    CHECK_EQ(u.jump_tables.size(), size_t(1));
}

// A jump that ends a function and goes to another one.
TEST_CASE(tail_calls) {
    for (const Cpu cpu : kBoth)
        for (const bool symbols : {true, false}) {
            Listing l(cpu);
            l.function("start", join(enter(cpu), join({bl("early"), bl("late"), bl("thunk")}, leave(cpu))));
            l.function("early", {i(Op::cmpi, 0, 0, 3, 0), bc(12, 2, "called"), b("framed")});                            // to a function that is called, and to one that makes a frame
            std::vector<Word> away = leave(cpu);
            away.back() = b("only_from_there");
            l.function("late", join(enter(cpu), away));                                                                  // after its own frame is gone
            l.function("called", {li(3, 1), blr()});
            l.function("framed", join(enter(cpu), join({bl("called")}, leave(cpu))));
            l.function("only_from_there", {li(3, 2), blr()});
            l.function("thunk", {i(Op::addi, 3, 3, -8), b("back")});
            l.gap("padding", {raw(0)});
            l.function("back", {li(3, 3), b("early")});
            tool::Unit u;
            CHECK(analysed(u, l.program("start", symbols)).empty());
            CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"early", ""}, {"late", ""}, {"called", ""}, {"framed", ""}, {"only_from_there", ""}, {"thunk", ""}, {"back", ""}}));
            CHECK(translates(u));
        }
}
// A thunk goes to a method that nothing calls and that shows no sign of being a function. Alone that is one function; with the method in a table of virtual functions it is two,
// because a call may go there. On the Cell the table names a descriptor, and that may lie between the functions, in the section of the code.
TEST_CASE(a_place_that_a_pointer_names) {
    enum { kNowhere, kInData, kInCode, kHalf };
    for (const Cpu cpu : kBoth)
        for (const int pointer : {kNowhere, kInData, kInCode, kHalf}) {
            const bool wide = cpu == Cpu::Cell;
            if (!wide && pointer > kInData) continue;
            Listing l(cpu);
            l.data("toc", {raw(0)});
            if (wide) l.bases("toc");
            const Word toc = wide ? address("toc") : raw(0);
            l.function("start", join(enter(cpu), join({bl("thunk")}, leave(cpu))));
            l.gap("constants", {pointer == kInCode ? address("method") : raw(0), toc, raw(0)});
            l.function("thunk", {i(Op::addi, 3, 3, -8), b("method")});
            l.block("method", {i(Op::lwz, 3, 0, 3), blr()});
            l.gap("after_method", {});
            l.data("descriptor", {pointer == kInData || pointer == kHalf ? address("method") : raw(0), pointer == kHalf ? raw(0) : toc});        // a half of one is some number
            tool::Unit u;
            CHECK(analysed(u, l.program("start", false)).empty());
            if (pointer == kInData || pointer == kInCode) CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"thunk", "method"}, {"method", "after_method"}}));
            else CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"thunk", ""}}));
            CHECK(translates(u));
        }
}

// Two ways into one routine. Where the second part has nothing to do with the first they are two functions, one running on into the other; where a loop crosses the
// place they are one, which can be entered there.
TEST_CASE(second_entries) {
    for (const bool symbols : {true, false}) {
        Listing l(Cpu::Broadway);
        l.function("start", join(enter(l.cpu()), join({bl("clean"), bl("crossed"), bl("user")}, leave(l.cpu()))));
        l.function("clean", {i(Op::cmpi, 0, 0, 3, 0), bc(12, 2, "clean_second"), i(Op::addi, 3, 3, 1)});
        l.block("clean_second", {i(Op::addi, 3, 3, 2), blr()});
        l.function("crossed", {li(4, 10), mtctr(4)});
        l.block("again", {i(Op::addi, 3, 3, 1)});
        l.block("crossed_second", {i(Op::addi, 3, 3, 2), bc(16, 0, "again"), blr()});
        l.function("user", {i(Op::cmpi, 0, 0, 3, 5), bc(12, 2, "clean_second"), i(Op::cmpi, 0, 0, 3, 6), bc(12, 2, "crossed_second"), blr()});
        tool::Unit u;
        CHECK(analysed(u, l.program("start", symbols)).empty());
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"clean", "clean_second"}, {"clean_second", "crossed"}, {"crossed", "", true, {"crossed_second"}}, {"user", ""}}));
        CHECK(translates(u));
    }
}
// A call that does not come back is the last instruction of its function.
TEST_CASE(calls_without_return) {
    for (const Cpu cpu : kBoth) {
        Listing l(cpu);
        l.function("start", join(enter(cpu), join({bl("fails"), bl("next")}, leave(cpu))));
        l.function("fails", join(enter(cpu), {bl("abort")}));
        l.function("unnamed", join(enter(cpu), leave(cpu)));                    // begins right behind the call
        l.function("abort", {i(Op::tw, 31, 0, 0)});
        l.gap("padding", {raw(0)});
        l.function("next", {blr()});
        tool::Unit u;
        CHECK(analysed(u, l.program("start", false)).empty());
        CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"fails", ""}, {"unnamed", ""}, {"abort", ""}, {"next", ""}}));
    }
}

// ---- the helpers that save and restore registers
void check_labels(const char* what, const tool::Unit& u, uint32_t first, const std::vector<uint32_t>& offsets) {
    for (const uint32_t offset : offsets) {
        const tool::Function* f = u.function_at(first + offset);
        if (!f || f->flat) std::printf("    %s: the label at +%u\n", what, offset);
        CHECK(f && !f->flat);
    }
}
std::vector<uint32_t> every(uint32_t step, uint32_t count) { std::vector<uint32_t> v; for (uint32_t k = 0; k < count; ++k) v.push_back(k * step); return v; }

TEST_CASE(helpers_of_the_750) {
    Listing l(Cpu::Gekko);
    l.function("start", join(enter(l.cpu()), join({bl("_savegpr_14"), raw(0x48000001)}, leave(l.cpu()))));               // the second call is written below
    const auto sled = [&](const char* name, Op op, uint32_t first_word, int bytes, const std::vector<Word>& end) {
        std::vector<Word> w;
        for (int r = 14; r < 32; ++r) w.push_back(i(op, r, (r - 32) * bytes, 11));
        CHECK_EQ(w[0].word, first_word);                                        // as decomp-toolkit has them
        l.function(name, join(w, end));
    };
    sled("_savefpr_14", Op::stfd, 0xD9CBFF70, 8, {blr()});
    sled("_restfpr_14", Op::lfd, 0xC9CBFF70, 8, {blr()});
    sled("_savegpr_14", Op::stw, 0x91CBFFB8, 4, {blr()});
    sled("_restgpr_14", Op::lwz, 0x81CBFFB8, 4, {blr()});
    sled("_restgpr_14_x", Op::lwz, 0x81CBFFB8, 4, {i(Op::lwz, 0, 4, 11), mtlr(0), mr(1, 11), blr()});
    l.function("_savev20", {raw(0x3980FF40), raw(0x7E8C01CE), blr()});          // the run time has these too; they are no instructions here
    l.function("last", {blr()});
    Program p = l.program("start", false);
    const uint32_t at = l["start"] + 4 * 4, to = l["_restgpr_14"] + 11 * 4, w = 0x48000001 | ((to - at) & 0x03FFFFFC);       // into the middle: r25
    for (int k = 0; k < 4; ++k) p.sections[0].bytes[4 * 4 + size_t(k)] = uint8_t(w >> (24 - 8 * k));
    tool::Unit u;
    CHECK(analysed(u, p).empty());
    for (const char* name : {"_savefpr_14", "_restfpr_14", "_savegpr_14", "_restgpr_14", "_restgpr_14_x"}) check_labels(name, u, l[name], every(4, 18));
    CHECK(!u.function_at(l["_savev20"]));
    CHECK_EQ(u.functions.size(), size_t(1 + 5 * 18 + 1));
    CHECK(translates(u));
}
TEST_CASE(helpers_of_the_cell) {
    Listing l(Cpu::Cell);
    l.function("start", join(enter(l.cpu()), leave(l.cpu())));
    const Word save_link = i(Op::std, 0, 16, 1), take_link = i(Op::ld, 0, 16, 1);
    const auto registers = [](Op op, int from, int to, int base) { std::vector<Word> w; for (int r = from; r < to; ++r) w.push_back(i(op, r, (r - 32) * 8, base)); return w; };
    l.function("_savegpr0_14", join(registers(Op::std, 14, 32, 1), {save_link, blr()}));
    l.function("_savegpr1_14", join(registers(Op::std, 14, 32, 12), {blr()}));
    l.function("_restgpr1_14", join(registers(Op::ld, 14, 32, 12), {blr()}));
    // LR is taken before r29, and r30 and r31 come again.
    l.function("_restgpr0_14", join(registers(Op::ld, 14, 29, 1), join({take_link, i(Op::ld, 29, -24, 1), mtlr(0), i(Op::ld, 30, -16, 1), i(Op::ld, 31, -8, 1), blr()},
        {i(Op::ld, 30, -16, 1), take_link, i(Op::ld, 31, -8, 1), mtlr(0), blr()})));
    std::vector<Word> save, restore;
    for (int r = 20; r < 32; ++r) {
        for (const Word& w : {li(12, (r - 32) * 16), i(Op::stvx, r, 12, 0)}) save.push_back(w);
        for (const Word& w : {li(12, (r - 32) * 16), i(Op::lvx, r, 12, 0)}) restore.push_back(w);
    }
    save.push_back(blr());
    restore.push_back(blr());
    CHECK(save[0].word == 0x3980FF40 && save[1].word == 0x7E8C01CE && restore[1].word == 0x7E8C00CE);
    l.function("_savevr_20", save);
    l.function("_restvr_20", restore);
    tool::Unit u;
    CHECK(analysed(u, l.program("start", false)).empty());
    CHECK_EQ(u.program.bytes(l["_savegpr0_14"], 4)[0], 0xF9);
    for (const char* name : {"_savegpr0_14", "_savegpr1_14", "_restgpr1_14"}) check_labels(name, u, l[name], every(4, 18));
    std::vector<uint32_t> labels = every(4, 16);                                // r14 to r29
    labels.push_back(21 * 4);                                                   // r30, behind the first return
    labels.push_back(22 * 4);                                                   // r31, where LR is taken
    check_labels("_restgpr0_14", u, l["_restgpr0_14"], labels);
    for (const char* name : {"_savevr_20", "_restvr_20"}) check_labels(name, u, l[name], every(8, 12));
    CHECK_EQ(u.functions.size(), size_t(1 + 4 * 18 + 2 * 12));
    CHECK(translates(u));
}

// ---- what the configuration and the loader say comes first
TEST_CASE(said_by_somebody) {
    Listing l(Cpu::Gekko);
    l.function("start", join(enter(l.cpu()), join({bl("stub"), bl("replaced")}, leave(l.cpu()))));
    l.function("stub", {lis(12, 0x1234), i(Op::lwz, 12, 8, 12), mtctr(12), bctr()});                                     // an import: nobody translates it
    l.function("replaced", {i(Op::mtspr, 913, 3), li(3, 1), blr()});                                                     // the port has a function for this one
    l.function("sized", {blr(), li(3, 1), blr()});                                                                       // of 12 bytes, the file says
    l.function("whole", {mflr(12), bl("inside"), mtlr(12), blr()});                                                      // flat, says the configuration
    l.block("inside", {li(3, 7), blr()});
    Program p = l.program("start", false);
    p.imports.push_back({l["stub"], "system", "something", 0, false});
    p.functions.push_back({l["sized"], kPpcAbsolute, 12, "sized"});
    tool::Unit u;
    u.options.host_functions = {l["replaced"]};
    u.options.flat_functions = {l["whole"]};
    u.options.functions[l["whole"]] = l.end("whole") - l["whole"];
    CHECK(analysed(u, p).empty());
    CHECK_FUNCTIONS(u, l, ({{"start", ""}, {"sized", ""}, {"whole", "", true}}));
    CHECK(u.gqr_known[1]);                                                      // what writes it is not translated
    CHECK(translates(u));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(what_the_code_leads_to);
RUN(data_between_functions);
RUN(functions_that_nobody_calls);
RUN(relocated_pointers);
RUN(tail_calls);
RUN(a_place_that_a_pointer_names);
RUN(second_entries);
RUN(calls_without_return);
RUN(helpers_of_the_750);
RUN(helpers_of_the_cell);
RUN(said_by_somebody);
TEST_MAIN_END
