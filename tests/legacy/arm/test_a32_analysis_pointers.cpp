// Functions that no call names, and data that looks like them: a32/pointers/code.hpp, relocations, the guesses of a loader, and how a wrong guess ends.
#include "a32/pointers/code.hpp"
#include "a32/switches/analysis.hpp"

using namespace analysis_test;

static void guest(Isa isa) {
    const pointers_test::Pointers p = pointers_test::pointers(isa);
    const Found f = analysed(p.program);
    CHECK(f.clean());
    std::set<uint32_t> expected, found;
    for (const char* name : {"main", "method", "doubles", "triples", "squares", "callback", "adds_one", "method0", "method1", "method2", "method3"}) expected.insert(p.at.at(name));
    for (const auto& [key, function] : f.analysis.functions) found.insert(key);
    CHECK(found == expected);
    if (found != expected) for (const uint32_t key : found) if (!expected.count(key)) std::printf("  %08X is no function\n", key);
    if (found != expected) for (const uint32_t key : expected) if (!found.count(key)) std::printf("  %08X was not found\n", key);
    for (const char* name : {"doubles", "triples", "squares", "method2"}) CHECK(f.at(p.at.at(name)) && f.at(p.at.at(name))->guess);
    for (const char* name : {"main", "callback", "adds_one"}) CHECK(f.at(p.at.at(name)) && !f.at(p.at.at(name))->guess);        // the callback stands in memory that nothing writes
}
TEST_CASE(the_guest_v4t) { guest(Isa::V4T); }
TEST_CASE(the_guest_v5te) { guest(Isa::V5TE); }

// A single word in data, in a segment of its own that the program writes to: nothing says that it is used, and the function behind it opens with a frame.
TEST_CASE(a_word_in_data) {
    A32Asm a(kBase);
    a.bx(14);
    for (int n = 0; n < 8; ++n) a.word(0);
    a.label("handler");
    a.push(0x4010);
    a.mov(4, reg(0));
    a.pop(0x4010);
    a.bx(14);
    Program p = program(a, Isa::V5TE);
    p.entry = kBase;
    Segment d;
    d.name = "data";
    d.address = 0x09000000;
    d.write = true;
    for (const uint32_t v : {1u, a.address("handler"), a.address("handler") + 2, 0u}) for (int n = 0; n < 4; ++n) d.bytes.push_back(uint8_t(v >> (8 * n)));
    d.size = 0x100;
    p.segments.push_back(d);
    const Found f = analysed(p);
    CHECK(f.clean());
    CHECK_EQ(f.analysis.functions.size(), size_t(2));
    CHECK(f.at(a.address("handler")) && f.at(a.address("handler"))->guess);
}

// Thumb code whose every byte is a letter, beside a string that decodes.
TEST_CASE(letters) {
    A32Asm a(kBase);
    a.bx(14);
    a.label("empty");                                                   // "pG"
    a.t_bx(14);
    a.label("getter");                                                  // "@h@CpG"
    a.t_ldr(0, 0, 4);
    a.t_alu(Alu::MUL, 0, 0);
    a.t_bx(14);
    a.label("string");                                                  // "A boat in a bottle"
    const std::string text = "A boat in a bottle";
    for (size_t n = 0; n < text.size(); n += 2) a.half(uint32_t(uint8_t(text[n])) | uint32_t(uint8_t(text[n + 1])) << 8);
    a.half(0);
    a.align(4);
    for (const char* name : {"empty", "getter", "string", "empty"}) a.word_of(name, 1);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.clean());
    CHECK(f.at(a.address("empty") + 1) != nullptr);
    CHECK(f.at(a.address("getter") + 1) != nullptr);
    CHECK(f.at(a.address("string") + 1) == nullptr);
}

// What the loader takes for a function and is none: a note, and no problem. What it takes for one and is one: without any other mark.
TEST_CASE(guesses_of_the_loader) {
    A32Asm a(kBase);
    a.bx(14);
    a.word(0xE1A00000);
    a.label("good");
    a.mov(0, imm(1));
    a.mov(1, imm(1));
    a.bx(14);
    a.label("bad");
    a.mov(0, imm(1));
    a.word(0xFFFFFFFF);
    Program p = program(a, Isa::V4T);
    p.entry = kBase;
    p.functions.push_back({a.address("good"), 0, "", true});
    p.functions.push_back({a.address("bad"), 0, "", true});
    const Found f = analysed(p);
    CHECK(f.clean());
    CHECK(f.at(a.address("good")) && f.at(a.address("good"))->guess);
    CHECK(f.at(a.address("bad")) == nullptr);
    CHECK(f.note(hex(a.address("bad"))));
}

// Relocations. A small number in a relocatable program is no address; a word with a relocation is one, but what is there may be data. A pointer into the middle of a
// function is a landing.
TEST_CASE(relocations) {
    A32Asm a(0);
    a.label("f");
    a.ldr_lit(0, "small");
    a.label("middle");
    a.add(0, 0, imm(1));
    a.bx(14);
    a.label("small");
    a.word(0x20);                                                       // looks like the address of g, and is a number
    for (int n = 0; n < 4; ++n) a.word(0);
    a.label("g");                                                       // 20
    a.mov(0, imm(2));
    a.bx(14);
    a.label("h");
    a.mov(0, imm(3));
    a.bx(14);
    a.label("text");
    a.word(0x74786574);
    a.word(0);
    a.label("pointers");
    a.word_of("h");
    a.word_of("text");
    a.word_of("middle");
    CHECK_EQ(a.address("g"), 0x20u);
    Program p = program(a, Isa::V6K, 0);
    p.relocatable = true;
    p.functions.push_back({0, 0, "f", false});
    const uint32_t at = a.address("pointers");
    p.pointers = {{at, a.address("h")}, {at + 4, a.address("text")}, {at + 8, a.address("middle")}};
    const Found f = analysed(p);
    CHECK(f.clean());
    CHECK(f.at(a.address("h")) != nullptr);
    CHECK(f.at(a.address("g")) == nullptr);
    CHECK(f.at(a.address("text")) == nullptr);
    CHECK(f.landings(0) == std::vector<uint32_t>{a.address("middle")});
}

// A relocated table of a switch: its words are cases and not functions.
TEST_CASE(relocated_switch) {
    A32Asm a(0);
    a.cmp(0, imm(2));
    a.mem(Mem::LDR, 15, 15, reg(0, LSL, 2), At::Offset, true, LS);
    a.b("d");
    a.label("table");
    for (const char* c : {"c0", "c1", "c2"}) a.word_of(c);
    for (const char* c : {"c0", "c1", "c2"}) { a.label(c); a.mov(0, imm(1)); a.bx(14); }
    a.label("d");
    a.bx(14);
    Program p = program(a, Isa::V6K, 0);
    p.relocatable = true;
    p.functions.push_back({0, 0, "f", false});
    int n = 0;
    for (const char* c : {"c0", "c1", "c2"}) {
        const uint32_t at = a.address("table") + uint32_t(4 * n++);
        p.pointers.push_back({at, a.address(c)});
        std::fill_n(p.segments[0].bytes.begin() + at, 4, uint8_t(0xEE));                // the file has something else there: only the relocation is right
    }
    const Found f = analysed(p);
    CHECK(f.clean());
    CHECK_EQ(f.analysis.functions.size(), size_t(1));
    CHECK(f.way(0, 4) == Way::Switch);
}

// A guess that holds together by itself, until the rest of the program shows that others read its middle as a literal.
TEST_CASE(a_guess_that_fails_later) {
    A32Asm a(kBase);
    a.label("table");
    a.word_of("g");
    a.word_of("no_function");
    a.label("no_function");                                             // pushes and returns, but the second word is a literal of g
    a.push(0x4000);
    a.label("literal");
    a.word(0xE3A00001);
    a.pop(0x8000);
    a.label("g");
    a.push(0x4000);
    a.ldr_lit(0, "literal");
    a.pop(0x8000);
    a.label("main");
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {a.address("main")});
    CHECK(f.clean());
    CHECK(f.at(a.address("g")) != nullptr);
    CHECK(f.at(a.address("no_function")) == nullptr);
    CHECK(f.note(hex(a.address("no_function"))));
}

TEST_MAIN_BEGIN
    RUN(the_guest_v4t);
    RUN(the_guest_v5te);
    RUN(a_word_in_data);
    RUN(letters);
    RUN(guesses_of_the_loader);
    RUN(relocations);
    RUN(relocated_switch);
    RUN(a_guess_that_fails_later);
TEST_MAIN_END
