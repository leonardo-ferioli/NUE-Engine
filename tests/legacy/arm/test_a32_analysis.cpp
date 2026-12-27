// The analysis of 32-bit code: which instructions make a function, and what each jump means. Programs are assembled here; labels say what is expected. Switches, pointers
// and functions that return in unusual ways have files of their own beside this one.
#include "a32/switches/analysis.hpp"

using namespace analysis_test;

constexpr uint32_t kNoInstruction = 0xFFFFFFFF;                         // on every one of the processors

// Both ways of a condition, and a literal between them that would decode.
TEST_CASE(blocks_and_literals) {
    A32Asm a(kBase);
    a.cmp(0, imm(0));
    a.b("else", EQ);
    a.ldr_lit(0, "literal");
    a.b("end");
    a.label("literal");
    a.word(0xE3A00001);                                                 // mov r0, #1
    a.label("else");
    a.mov(0, imm(2));
    a.label("end");
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.clean());
    CHECK_EQ(f.analysis.functions.size(), size_t(1));
    CHECK_EQ(f.at(kBase)->code.size(), size_t(6));
    CHECK(!f.has(kBase, a.address("literal")));
    CHECK(f.analysis.constants == std::set<uint32_t>{a.address("literal")});
    CHECK_EQ(f.at(kBase)->data.at(a.address("literal")), 4u);
    CHECK_EQ(f.at(kBase)->end(), a.address("end") + 4);
}
TEST_CASE(blocks_and_literals_thumb) {
    A32Asm a(kBase);
    a.t_cmp(0, 0);
    a.t_b("else", EQ);
    a.t_ldr_lit(0, "literal");
    a.t_b("end");
    a.align(4);
    a.label("literal");
    a.word(0x20012001);                                                 // movs r0, #1, twice
    a.label("else");
    a.t_mov(0, 2);
    a.label("end");
    a.t_bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase + 1});
    CHECK(f.clean());
    CHECK_EQ(f.analysis.functions.size(), size_t(1));
    CHECK_EQ(f.at(kBase + 1)->code.size(), size_t(6));
    CHECK(!f.has(kBase + 1, a.address("literal")) && !f.has(kBase + 1, a.address("literal") + 2));
}

// Every way back to the caller. The last instruction of each is the return; behind it stands no instruction, so that going on would be a problem.
TEST_CASE(returns) {
    struct Way_back { const char* name; bool thumb; void (*make)(A32Asm&); };
    static const Way_back kWays[] = {
        {"bx lr", false, [](A32Asm& a) { a.bx(14); }},
        {"mov pc, lr", false, [](A32Asm& a) { a.mov(15, reg(14)); }},
        {"pop {r4, pc}", false, [](A32Asm& a) { a.push(0x4010); a.bl("leaf"); a.pop(0x8010); }},
        {"pop {r4, lr}; bx lr", false, [](A32Asm& a) { a.push(0x4010); a.bl("leaf"); a.pop(0x4010); a.bx(14); }},
        {"ldr pc, [sp], #4", false, [](A32Asm& a) { a.mem(Mem::STR, 14, 13, -4, At::Pre); a.bl("leaf"); a.mem(Mem::LDR, 15, 13, 4, At::Post); }},
        {"through another register", false, [](A32Asm& a) { a.push(0x10); a.mov(4, reg(14)); a.bl("leaf"); a.mov(1, reg(4)); a.pop(0x10); a.bx(1); }},
        {"the old frame", false, [](A32Asm& a) { a.mov(12, reg(13)); a.push(0xD800); a.sub(11, 12, imm(4)); a.sub(13, 13, imm(64)); a.bl("leaf"); a.ldm(11, 0xA800, Block::DB); }},
        {"a stack that was lost", false, [](A32Asm& a) { a.push(0x4010); a.sub(13, 13, reg(0)); a.bl("leaf"); a.pop(0x8010); }},
        {"bx lr in Thumb", true, [](A32Asm& a) { a.t_bx(14); }},
        {"mov pc, lr in Thumb", true, [](A32Asm& a) { a.t_mov_any(15, 14); }},
        {"pop {r3}; bx r3", true, [](A32Asm& a) { a.t_push(0x10, true); a.t_bl("t_leaf"); a.t_pop(0x10, false); a.t_pop(0x08, false); a.t_bx(3); }},
        {"with arguments on the stack", true, [](A32Asm& a) { a.t_push(0x0F, false); a.t_push(0x08, true); a.t_bl("t_leaf"); a.t_pop(0x08, false); a.t_pop(0x08, false); a.t_add_sp(16); a.t_bx(3); }},
        {"pop {pc}", true, [](A32Asm& a) { a.t_push(0, true); a.t_bl("t_leaf"); a.t_pop(0, true); }},
    };
    for (const Way_back& w : kWays) {
        A32Asm a(kBase);
        w.make(a);
        const uint32_t end = a.here();
        a.half(0xFFFF);
        a.align(4);
        a.word(kNoInstruction);
        a.label("leaf");
        a.bx(14);
        a.label("t_leaf");
        a.t_bx(14);
        const uint32_t key = kBase | uint32_t(w.thumb);
        const Found f = analysed(a, Isa::V5TE, {key});
        const bool good = f.clean() && f.way(key, end - (w.thumb ? 2 : 4)) == Way::Return && f.at(key)->returns && f.at(key)->end() == end;
        CHECK(good);
        if (!good) std::printf("  ... %s\n", w.name);
    }
}
TEST_CASE(conditional_returns_go_on) {
    A32Asm a(kBase);
    a.cmp(0, imm(0));
    a.bx(14, EQ);
    a.mov(0, imm(1));
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.clean());
    CHECK_EQ(f.at(kBase)->code.size(), size_t(4));
    CHECK(f.way(kBase, kBase + 4) == Way::Return);
}

// Two ways out with opposite conditions on the same flags: nothing runs behind them. A flag that changes in between ends that.
TEST_CASE(opposite_conditions) {
    A32Asm a(kBase);
    a.push(0x4010);
    a.cmp(1, imm(0));
    a.bx(0, PL);
    a.ldm(13, 0x8010, Block::IA, true, false, MI);
    a.word(kNoInstruction);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.clean());
    CHECK_EQ(f.at(kBase)->code.size(), size_t(4));
    A32Asm b(kBase);
    b.cmp(1, imm(0));
    b.bx(0, PL);
    b.subs(1, 1, imm(1));
    b.bx(14, MI);
    b.word(kNoInstruction);
    CHECK(analysed(b, Isa::V5TE, {kBase}).problem("08000010"));
}

TEST_CASE(calls_through_registers) {
    A32Asm a(kBase);
    a.push(0x4010);                                                     // 00
    a.mov(4, reg(0));
    a.mov(14, reg(15));
    a.bx(4);                                                            // 0C: to somewhere
    a.mov(14, reg(15));
    a.ldr(15, 4, 8);                                                    // 14: through memory
    a.cmp(0, imm(0));
    a.mov(14, reg(15), NE);
    a.bx(4, NE);                                                        // 20: a hook, called when it is set
    a.ldr_lit(3, "literal");
    a.mov(14, reg(15));
    a.bx(3);                                                            // 2C: to a constant
    a.mov(14, reg(15));
    a.b("g");                                                           // 34: a branch that calls
    a.adr(14, "later");
    a.bx(4);                                                            // 3C: comes back further on
    a.label("literal");
    a.word_of("t", 1);
    a.label("later");
    a.pop(0x4010);
    a.bx(14);
    a.label("g");
    a.bx(14);
    a.label("t");
    a.t_bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.clean());
    for (const uint32_t at : {0x0Cu, 0x14u, 0x20u, 0x2Cu, 0x34u, 0x3Cu}) CHECK(f.way(kBase, kBase + at) == Way::Call);
    for (const uint32_t at : {0x0Cu, 0x14u, 0x20u, 0x2Cu, 0x34u}) { const a32::Site* const s = f.site(kBase, kBase + at); CHECK(s && s->back == kBase + at + 4); }
    CHECK_EQ(f.site(kBase, kBase + 0x3C)->back, a.address("later"));
    CHECK_EQ(f.target(kBase, kBase + 0x0C), a32::kUnknown);
    CHECK_EQ(f.target(kBase, kBase + 0x2C), a.address("t") + 1);
    CHECK(f.at(a.address("t") + 1) != nullptr);
    CHECK_EQ(f.target(kBase, kBase + 0x34), a.address("g"));
    CHECK(f.at(a.address("g")) != nullptr);
    CHECK(f.has(kBase, a.address("later")));
}
TEST_CASE(calls_through_registers_thumb) {
    A32Asm a(kBase);
    a.t_push(0, true);                                                  // 00
    a.t_mov_any(14, 15);
    a.t_mov_any(15, 3);                                                 // 04: mov lr, pc; mov pc, r3
    a.t_ldr_lit(2, "literal");
    a.t_bl("via_r2");                                                   // 08: the way of the ARMv4T, which has no blx
    a.t_pop(0x08, false);
    a.t_bx(3);
    a.align(4);
    a.label("literal");
    a.word_of("g");
    a.label("via_r2");
    a.t_bx(2);
    a.half(0x46C0);
    a.label("via_r3");
    a.t_bx(3);
    a.half(0x46C0);
    a.label("g");
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase + 1});
    CHECK(f.clean());
    CHECK(f.way(kBase + 1, kBase + 4) == Way::Call);
    CHECK_EQ(f.site(kBase + 1, kBase + 4)->back, kBase + 7);
    const a32::CodeFunction* const via = f.at(a.address("via_r2") + 1);
    CHECK(via != nullptr);
    if (via) CHECK(via->through == 2 && via->code.size() == 1 && f.way(via->key, a.address("via_r2")) == Way::Jump);
    CHECK(f.at(a.address("g")) && !f.at(a.address("g"))->guess);        // the value of r2 at the call says where it goes
}
// An interrupt handler of an SDK: it calls through a table, and has the callee come back into another function.
TEST_CASE(a_return_address_of_another_function) {
    A32Asm a(kBase);
    a.push(0x4000);
    a.ldr(0, 0);
    a.ldr_lit(14, "literal");
    a.bx(0);                                                            // 0C
    a.label("literal");
    a.word_of("after");
    a.label("after");
    a.pop(0x4000);
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.clean());
    CHECK(f.way(kBase, kBase + 0x0C) == Way::Call);
    CHECK_EQ(f.site(kBase, kBase + 0x0C)->back, a.address("after"));
}

TEST_CASE(veneers) {
    A32Asm a(kBase);
    a.label("to_thumb");                                                // ARM's and Metrowerks' veneer
    a.word(0xE59FC000);                                                 // ldr r12, [pc]
    a.bx(12);
    a.word_of("t", 1);
    a.label("jump");                                                    // ldr pc, [pc, #-4]
    a.word(0xE51FF004);
    a.word_of("g");
    a.label("in_steps");
    a.add(12, 15, imm(0x10));                                           // 0x14 + 8 + 0x10 + 0x100
    a.add(12, 12, imm(0x100));
    a.bx(12);
    a.label("to_arm");
    a.t_bx(15);
    a.half(0x46C0);
    a.label("behind");
    a.b("g");
    a.label("pushed");                                                  // Thumb to ARM as Metrowerks writes it
    a.t_ldr_lit(2, "g_pointer");
    a.t_push(0x04, false);
    a.t_mov_any(2, 12);
    a.t_pop(0, true);
    a.label("g_pointer");
    a.word_of("g");
    a.label("g");
    a.bx(14);
    a.label("t");
    a.t_bx(14);
    a.align(4);
    while (a.here() < kBase + 0x14 + 8 + 0x110) a.word(kNoInstruction);
    a.label("far");
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {a.address("to_thumb"), a.address("jump"), a.address("in_steps"), a.address("to_arm") + 1, a.address("pushed") + 1});
    CHECK(f.clean());
    const auto goes = [&](const std::string& from, uint32_t state, uint32_t at, uint32_t to) {
        const uint32_t key = a.address(from) | state;
        CHECK(f.way(key, a.address(from) + at) == Way::Jump);
        CHECK_EQ(f.target(key, a.address(from) + at), to);
        CHECK(f.at(to) != nullptr);
    };
    goes("to_thumb", 0, 4, a.address("t") + 1);
    goes("jump", 0, 0, a.address("g"));
    goes("in_steps", 0, 8, a.address("far"));
    goes("to_arm", 1, 0, a.address("behind"));
    goes("pushed", 1, 6, a.address("g"));
}
// One of two addresses, by a condition: both are functions.
TEST_CASE(one_of_two_functions) {
    A32Asm a(kBase);
    a.cmp(0, imm(0));
    a.dp(ADD, 3, 15, imm(0x0C), false, EQ);
    a.dp(ADD, 3, 15, imm(0x0C), false, NE);
    a.bx(3);                                                            // 0C
    a.word(kNoInstruction);
    a.label("one");                                                     // 14 + ... : 04 + 8 + 0C = 18
    a.nop();
    a.label("first");
    a.bx(14);
    a.label("second");                                                  // 08 + 8 + 0C = 1C
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.clean());
    CHECK(f.at(a.address("first")) && !f.at(a.address("first"))->guess);
    CHECK(f.at(a.address("second")) && !f.at(a.address("second"))->guess);
    CHECK(f.way(kBase, kBase + 0x0C) == Way::Jump);
}
// The two halves of a Thumb bl, apart.
TEST_CASE(halves_of_a_call) {
    A32Asm a(kBase);
    a.t_push(0x10, true);
    a.half(0xF000);                                                     // lr = 02 + 4
    a.t_mov(0, 1);
    a.half(0xF800 | 5);                                                 // 06: to 06 + 0A = 10
    a.t_pop(0x10, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    a.half(0xFFFF);
    a.label("g");
    a.t_bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase + 1});
    CHECK(f.clean());
    CHECK_EQ(a.address("g"), kBase + 0x10);
    CHECK(f.way(kBase + 1, kBase + 6) == Way::Call);
    CHECK_EQ(f.target(kBase + 1, kBase + 6), kBase + 0x11);
    CHECK(f.at(kBase + 0x11) != nullptr);
}

// A function that falls into the next one, and one that ends in a branch to another: neither has the other's code.
TEST_CASE(tail_calls) {
    A32Asm a(kBase);
    a.add(0, 0, imm(1));
    a.label("g");
    a.add(0, 0, imm(2));
    a.b("h");
    a.label("i");
    a.bl("h");
    a.b("g", EQ);
    a.b("h");
    a.label("h");
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase, a.address("g"), a.address("i")});
    CHECK(f.clean());
    CHECK_EQ(f.at(kBase)->code.size(), size_t(1));
    CHECK_EQ(f.at(a.address("g"))->code.size(), size_t(2));
    CHECK_EQ(f.target(a.address("g"), a.address("g") + 4), a.address("h"));
    CHECK_EQ(f.at(a.address("i"))->code.size(), size_t(3));             // what it calls is another function, also where it jumps there
}

// A size that the program knows: what lies outside belongs to others, and who jumps into the middle arrives at a landing.
TEST_CASE(sizes) {
    A32Asm a(kBase);
    a.cmp(0, imm(0));
    a.b("outside", EQ);
    a.label("middle");
    a.mov(0, imm(1));
    a.bx(14);
    a.label("outside");
    a.mov(0, imm(2));
    a.bx(14);
    a.label("g");
    a.mov(0, imm(3));
    a.b("middle");
    Program p = program(a, Isa::V4T);
    p.functions.push_back({kBase, 16, "f", false});
    p.functions.push_back({a.address("g"), 0, "g", false});
    const Found f = analysed(p);
    CHECK(f.clean());
    CHECK_EQ(f.at(kBase)->code.size(), size_t(4));
    CHECK(f.at(a.address("outside")) != nullptr);
    CHECK_EQ(f.at(a.address("g"))->code.size(), size_t(2));
    CHECK(f.landings(kBase) == std::vector<uint32_t>{a.address("middle")});
    CHECK(f.at(a.address("middle")) == nullptr);
    Options o;                                                          // the options know better
    o.functions[kBase] = 24;
    const Found told = analysed(p, o);
    CHECK_EQ(told.at(kBase)->code.size(), size_t(6));
    CHECK(told.at(a.address("outside")) == nullptr);
    CHECK(told.note("24 bytes, as the options say, and not 16"));
}

// Functions that end in the same code: a copy each when it is short, a function of its own when it is long, a landing when the owner's loop goes through the place.
static Found shared(int length, bool loop, A32Asm& a) {
    a.cmp(0, imm(5));                                                   // f
    a.label("again");
    a.add(1, 1, imm(1));
    if (loop) for (int n = 0; n < 70; ++n) a.add(2, 2, imm(1));
    a.label("tail");
    for (int n = 0; n < length; ++n) a.add(0, 0, imm(1));
    if (loop) { a.subs(3, 3, imm(1)); a.b("again", NE); }
    a.bx(14);
    a.label("g");
    a.mov(1, imm(0));
    a.b("tail");
    return analysed(a, Isa::V4T, {kBase, a.address("g")});
}
TEST_CASE(shared_code) {
    {
        A32Asm a(kBase);
        const Found f = shared(10, false, a);
        CHECK(f.clean());
        CHECK_EQ(f.analysis.functions.size(), size_t(2));
        CHECK(f.has(kBase, a.address("tail")) && f.has(a.address("g"), a.address("tail")));
    }
    {
        A32Asm a(kBase);
        const Found f = shared(100, false, a);
        CHECK(f.clean());
        CHECK(f.at(a.address("tail")) != nullptr);
        CHECK_EQ(f.at(kBase)->code.size(), size_t(2));
        CHECK_EQ(f.at(a.address("g"))->code.size(), size_t(2));
        CHECK_EQ(f.target(a.address("g"), a.address("g") + 4), a.address("tail"));
        CHECK(f.note("a function of its own"));
    }
    {
        A32Asm a(kBase);
        const Found f = shared(100, true, a);
        CHECK(f.clean());
        CHECK(f.at(a.address("tail")) == nullptr);
        CHECK(f.has(kBase, a.address("tail")));
        CHECK_EQ(f.at(a.address("g"))->code.size(), size_t(2));
        CHECK(f.landings(kBase) == std::vector<uint32_t>{a.address("tail")});
        CHECK(f.note("a landing there"));
    }
}

// What is wrong in code that is certain. Each is said once, with the place, and what can be done.
TEST_CASE(problems) {
    A32Asm a(kBase);
    a.mov(0, imm(1));
    a.word(kNoInstruction);
    Found f = analysed(a, Isa::V4T, {kBase});
    CHECK_EQ(f.unit.problems.size(), size_t(1));
    CHECK(f.problem("test_08000000: 08000004") && f.problem("FFFFFFFF") && f.problem("no_return"));
    CHECK(f.has(kBase, kBase + 4));                                     // with allow_problems it stops there

    A32Asm b(kBase);
    b.mov(0, imm(1));                                                   // the program ends
    f = analysed(b, Isa::V4T, {kBase});
    CHECK_EQ(f.unit.problems.size(), size_t(1));
    CHECK(f.problem("behind 08000000"));

    A32Asm c(kBase);
    c.mov(0, imm(1));
    c.label("table");
    c.bx(14);
    Options o;
    o.data[c.address("table")] = 4;
    f = analysed(c, Isa::V4T, {kBase}, o);
    CHECK(f.problem("calls data"));

    A32Asm d(kBase);
    d.bx(14);
    f = analysed(d, Isa::V4T, {kBase, 0x09000000});
    CHECK(f.problem("09000000"));
    o = {};
    o.entries_file = "missed.txt";                                      // a list that may be about other programs too
    f = analysed(d, Isa::V4T, {kBase, 0x09000000}, o);
    CHECK(f.unit.problems.empty() && f.note("09000000"));
}

TEST_CASE(a_summary) {
    A32Asm a(kBase);
    a.bl("g");
    a.label("g");
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(!f.unit.notes.empty() && f.unit.notes[0].find("2 functions (2 ARM, 0 Thumb) with 2 instructions") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(blocks_and_literals);
    RUN(blocks_and_literals_thumb);
    RUN(returns);
    RUN(conditional_returns_go_on);
    RUN(opposite_conditions);
    RUN(calls_through_registers);
    RUN(calls_through_registers_thumb);
    RUN(a_return_address_of_another_function);
    RUN(veneers);
    RUN(one_of_two_functions);
    RUN(halves_of_a_call);
    RUN(tail_calls);
    RUN(sizes);
    RUN(shared_code);
    RUN(problems);
    RUN(a_summary);
TEST_MAIN_END
