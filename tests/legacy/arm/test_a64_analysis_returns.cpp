// What a ret means in 64-bit code, who comes back and where: every row of the table "Calls and returns" in src/legacy/arm/a64/analyse/README.md.
#include "a64/switches/analysis.hpp"

using namespace a64_test;

namespace {
// The shape of setjmp: the return address, the stack pointer and all registers that a function has to keep go to x0. d8 to d15 too, as every C library does.
void write_setjmp(Guest& g, const char* name) {
    g.label(name);
    for (uint32_t r = 19; r < 29; r += 2) g.stp(r, r + 1, 0, int32_t(r - 19) * 8);
    g.stp(29, 30, 0, 80);
    g.add(2, 31, 0);
    g.str(2, 0, 104);
    for (uint32_t r = 8; r < 16; r += 2) g.word(0x6D000000 | (112 + (r - 8) * 8) / 8 << 15 | (r + 1) << 10 | 0 << 5 | r);          // stp dN, dN+1, [x0, #n]
    g.movz(0, 0);
    g.ret();
}
void write_longjmp(Guest& g, const char* name) {
    g.label(name);
    for (uint32_t r = 19; r < 29; r += 2) g.ldp(r, r + 1, 0, int32_t(r - 19) * 8);
    g.ldp(29, 30, 0, 80);
    g.ldr(2, 0, 104);
    g.add(31, 2, 0);
    g.cmp_w(1, 0);
    g.word(0x1A9F1420);                                                                                                         // csinc w0, w1, wzr, ne
    g.label(std::string(name) + " leaves");
    g.br(30);
}
}  // namespace

TEST_CASE(plain) {
    Guest g;
    g.label("leaf");
    g.ret();
    g.label("frame");
    g.stp_pre(29, 30, 31, -32);
    g.add(29, 31, 0);
    g.str(19, 31, 16);
    g.bl("leaf");
    g.ldr(19, 31, 16);
    g.ldp_post(29, 30, 31, 32);
    g.label("frame ret");
    g.ret();
    g.label("any size");                                                    // alloca: sp comes back from x29
    g.stp_pre(29, 30, 31, -16);
    g.add(29, 31, 0);
    g.add(8, 31, 0);
    g.sub_reg(8, 8, 0);
    g.add(31, 8, 0);
    g.bl("leaf");
    g.add(31, 29, 0);
    g.ldp_post(29, 30, 31, 16);
    g.label("any size ret");
    g.ret();
    g.label("by x9");
    g.mov(9, 30);
    g.movz(30, 0);
    g.label("by x9 ret");
    g.ret(9);
    g.label("by x9 over a call");                                           // which may use x9: whoever wrote this knows that it does not, and the running code looks
    g.mov(9, 30);
    g.bl("leaf");
    g.label("by x9 over a call ret");
    g.ret(9);
    g.label("by br");                                                       // `br x30` is a return as well
    g.label("by br ret");
    g.br(30);
    g.label("who knows");
    g.csel(9, 30, 1, EQ);
    g.label("who knows ret");
    g.ret(9);
    g.label("end");
    const Found r = analysed(g.program({{"leaf", ""}, {"frame", ""}, {"any size", ""}, {"by x9", ""}, {"by x9 over a call", ""}, {"by br", ""}, {"who knows", ""}}));
    CHECK(r.clean());
    CHECK(r.way(g.offset("leaf"), g.offset("leaf")) == Way::Return);
    CHECK(r.way(g.offset("frame"), g.offset("frame ret")) == Way::Return);
    CHECK(r.way(g.offset("any size"), g.offset("any size ret")) == Way::Return);
    CHECK(r.way(g.offset("by x9"), g.offset("by x9 ret")) == Way::Return);
    CHECK(r.way(g.offset("by x9 over a call"), g.offset("by x9 over a call ret")) == Way::ReturnOrGo);
    CHECK(r.way(g.offset("by br"), g.offset("by br ret")) == Way::Return);
    CHECK(r.way(g.offset("who knows"), g.offset("who knows ret")) == Way::ReturnOrGo);
    CHECK_EQ(r.analysis.functions.size(), size_t(7));
    for (const auto& [o, f] : r.analysis.functions) CHECK(f.returns && !f.part && !f.guess && f.resumes.empty());
}

// ---- setjmp and longjmp by shape, by name, through a thunk, and a switch of stacks that is both
TEST_CASE(twice) {
    Guest g;
    write_setjmp(g, "save");
    write_longjmp(g, "leave");
    g.label("thunk");
    g.b("save");
    g.label("f");
    g.stp_pre(29, 30, 31, -16);
    g.bl("save");
    g.label("back 1");
    g.cbnz(0, "out");
    g.bl("thunk");
    g.label("back 2");
    g.cbnz(0, "out");
    g.bl("named");
    g.label("back 3");
    g.cbnz(0, "out");
    g.bl("leave");
    g.word(0xFFFFFFFF);                                                     // nobody comes back here
    g.label("out");
    g.ldp_post(29, 30, 31, 16);
    g.ret();
    g.imported("slot", "setjmp");
    g.stub("named", "slot");
    const Found r = analysed(g.program({{"f", ""}, {"thunk", ""}}));
    CHECK(r.clean());
    CHECK(same(r.analysis.returns_twice, places(g, {"save", "thunk", "named"})));
    CHECK(same(r.resumes(g.offset("f")), places(g, {"back 1", "back 2", "back 3"})));
    CHECK(r.resumes(g.offset("thunk")).empty());
    CHECK(r.way(g.offset("leave"), g.offset("leave leaves")) == Way::Go);
    CHECK(r.has(g.offset("leave")) && !r.at(g.offset("leave"))->returns);
    CHECK_EQ(r.unit.options.no_return.count(g.offset("leave")), size_t(1));
    CHECK_EQ(r.analysis.stubs.count(g.offset("named")), size_t(1));
    if (r.analysis.stubs.count(g.offset("named"))) CHECK_STR(r.analysis.stubs.at(g.offset("named")).c_str(), "setjmp");
}
TEST_CASE(another_stack) {
    Guest g;
    g.label("change");                                                      // change(from, to): the end of one coroutine's turn and the beginning of another's
    for (uint32_t r = 19; r < 29; r += 2) g.stp(r, r + 1, 0, int32_t(r - 19) * 8);
    g.stp(29, 30, 0, 80);
    g.add(9, 31, 0);
    g.str(9, 0, 96);
    for (uint32_t r = 19; r < 29; r += 2) g.ldp(r, r + 1, 1, int32_t(r - 19) * 8);
    g.ldp(29, 30, 1, 80);
    g.ldr(9, 1, 96);
    g.add(31, 9, 0);
    g.label("ret");
    g.ret();
    g.label("f");
    g.stp_pre(29, 30, 31, -16);
    g.bl("change");
    g.label("behind");
    g.ldp_post(29, 30, 31, 16);
    g.ret();
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(r.way(g.offset("change"), g.offset("ret")) == Way::Go);
    CHECK(r.note("a switch of stacks"));
    CHECK(r.at(g.offset("change"))->returns);                               // what stands behind a call of it runs later
    CHECK_EQ(r.size(g.offset("f")), g.offset("behind") + 8 - g.offset("f"));
}

TEST_CASE(over_a_word) {                                                    // a call with a number behind it, which the callee reads and steps over
    Guest g;
    g.label("number");
    g.ldr_w(0, 30);
    g.add(30, 30, 4);
    g.ret();
    g.label("f");
    g.mov(19, 30);
    g.label("call");
    g.bl("number");
    g.word(0xFFFFFFFF);
    g.label("behind");
    g.add(0, 0, 1);
    g.ret(19);
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(r.has(g.offset("f")) && same(r.at(g.offset("f"))->after_word, places(g, {"call"})));
    CHECK_EQ(r.size(g.offset("f")), g.offset("behind") + 8 - g.offset("f"));
}

// ---- nobody comes back
TEST_CASE(never) {
    Guest g;
    g.label("forever");
    g.b("forever");
    g.label("gives up");                                                    // only because of what it calls
    g.stp_pre(29, 30, 31, -16);
    g.bl("forever");
    g.word(0x94000001);                                                     // data that looks like a call of the word behind it
    g.word(0xD503201F);
    g.word(0xFFFFFFFF);
    g.label("f");
    g.cbz(0, "bad");
    g.ret();
    g.label("bad");
    g.bl("stub");
    g.word(0xFFFFFFFF);
    g.label("g");
    g.cbz(0, "worse");
    g.ret();
    g.label("worse");
    g.b("gives up");                                                        // a tail call of it
    g.label("traps");
    g.brk();
    g.label("h");
    g.stp_pre(29, 30, 31, -16);
    g.bl("unknown");                                                        // its last word. Whoever measured h knew that nobody comes back
    g.label("h end");
    g.nop();
    g.nop();
    g.label("after");
    g.ret();
    g.imported("slot", "abort");
    g.stub("stub", "slot");
    g.imported("slot 2", "_ZN2nn4os99SomethingE");
    g.stub("unknown", "slot 2");
    const Found r = analysed(g.program({{"f", ""}, {"g", ""}, {"gives up", ""}, {"traps", ""}, {"h", "h end"}, {"after", ""}}));
    CHECK(r.clean());
    CHECK(same(r.starts(), places(g, {"forever", "gives up", "f", "g", "traps", "h", "after", "stub", "unknown"})));
    Set never;
    for (const auto& [o, f] : r.analysis.functions) if (!f.returns) never.insert(o);
    CHECK(same(never, places(g, {"forever", "gives up", "traps", "h", "stub"})));
    for (const uint32_t o : never) CHECK_EQ(r.unit.options.no_return.count(o), size_t(1));
    CHECK_EQ(r.size(g.offset("gives up")), 8u);
}
TEST_CASE(told_that_it_never_comes_back) {
    Guest g;
    g.label("ends");
    g.svc(7);
    g.ret();                                                                // as every stub of a system call
    g.label("f");
    g.bl("ends");
    g.nop();
    g.word(0xFFFFFFFF);
    Found r = analysed(g.program({{"f", ""}, {"ends", ""}}));
    CHECK(r.note("is reached as code"));
    Options o;
    o.no_return = {g.offset("ends")};
    r = analysed(g.program({{"f", ""}, {"ends", ""}}), o);
    CHECK(!r.note("is reached as code"));
    CHECK_EQ(r.size(g.offset("f")), 4u);
}

// ---- loops that wait
TEST_CASE(waiting) {
    Guest g;
    g.label("f");
    g.label("load");                                                        // while (!*flag);
    g.ldr_w(8, 0);
    g.label("spin 1");
    g.word(0x34FFFFE8);                                                     // cbz w8, load
    g.label("locked");
    g.ldaxr(8, 1);
    g.label("spin 2");
    g.cbnz(8, "locked");                                                    // waits until the lock is free
    g.movz(9, 1);
    g.stxr(10, 9, 1);
    g.cbnz(10, "locked");                                                   // tries again: not a wait
    g.label("yielding");
    g.word(0xD503203F);                                                     // yield
    g.ldr(8, 2);
    g.cmp_x(8, 5);
    g.label("spin 3");
    g.b_cond("yielding", NE);
    g.label("list");                                                        // a search through a list gets somewhere by itself
    g.ldr(3, 3);
    g.cbnz(3, "list");
    g.label("count");
    g.subs(4, 4, 1);
    g.b_cond("count", NE);
    g.label("clear");
    g.str(31, 5);
    g.ldr(6, 7);
    g.cbz(6, "clear");
    g.ret();
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(r.has(g.offset("f")) && same(r.at(g.offset("f"))->spins, places(g, {"spin 1", "spin 2", "spin 3"})));
}

// ---- resume points that somebody else names
TEST_CASE(told_where_it_comes_back) {
    Guest g;
    g.label("f");
    g.stp_pre(29, 30, 31, -16);
    g.blr(1);                                                               // setjmp through a pointer: nothing shows that
    g.label("back");
    g.ldp_post(29, 30, 31, 16);
    g.ret();
    g.label("stored");                                                      // its own address, for later
    g.adr(8, "later");
    g.str(8, 0);
    g.ret();
    g.label("later");
    g.movz(0, 1);
    g.ret();
    Options o;
    o.landing_points = {g.offset("back"), 0x9000};
    const Found r = analysed(g.program({{"f", ""}, {"stored", ""}}), o);
    CHECK(same(r.resumes(g.offset("f")), places(g, {"back"})));
    CHECK(r.problem("landing_points: 9000 is in no function"));
    CHECK_EQ(r.unit.problems.size(), size_t(1));
    CHECK(r.has(g.offset("later")));                                        // a function of its own: nothing else gets there
}

TEST_MAIN_BEGIN
RUN(plain);
RUN(twice);
RUN(another_stack);
RUN(over_a_word);
RUN(never);
RUN(told_that_it_never_comes_back);
RUN(waiting);
RUN(told_where_it_comes_back);
TEST_MAIN_END
