// Functions that no call names: what counts as an address of one, and what does not.
#include "analysis/program.hpp"

using namespace analysis_test;

namespace {
void aligned(Asm& a, const std::string& name, uint32_t n) { block(a, name, n); a.label(name + ".end"); a.align(16); }
}

// Three functions in a vtable, and a place in the middle of a loop: two addresses in a row are functions wherever they point, and the loop is not cut there.
TEST_CASE(vtable) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"count"});
    a.label("count");
    mov(a, ecx, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    a.label("again");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.label("middle");
    a.op(ZYDIS_MNEMONIC_DEC, {ecx});
    a.jcc(kNotZero, "again");
    a.ret();
    a.label("count.end");
    a.align(16);
    for (int n = 0; n < 3; ++n) aligned(a, "v" + std::to_string(n), n);
    aligned(a, "called", 5);
    a.label("v3");                                                              // nothing else calls the one before
    a.call("called");
    a.ret();
    m.data.word(5);
    words(m.data, "vtable", {"v0", "v1", "v2", "middle", "v3"});
    m.data.word(0);
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"count", Start::Called}, {"middle", Start::Pointer}, {"v0", Start::Pointer}, {"v1", Start::Pointer}, {"v2", Start::Pointer},
        {"v3", Start::Pointer}, {"called", Start::Called}}));
    CHECK(m.body("count", {{"count", "count.end"}}));
    CHECK(m.body("middle", {{"again", "count.end"}}));                          // its own copy, from there on
    CHECK(m.says("count", "goto loc_") && !m.says("count", "X86_CALL(t_0001"));
    CHECK(m.says("middle", "goto loc_"));
    CHECK(m.translates());
}

// A number alone has to look like more: here one is a function, and the others are a place in the middle of one, a text, a place inside an instruction, zeros, code that
// ends in no instruction, and code that calls into the middle of something.
TEST_CASE(single_words) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"known"});
    a.label("known");
    mov(a, eax, imm(0x00012345));
    a.label("inner");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.ret();
    a.align(16);
    aligned(a, "callback", 1);
    a.label("text");
    a.text("Sorry, wrong address");
    a.align(16);
    a.label("zeros");
    for (int n = 0; n < 16; ++n) a.raw({0});
    a.raw({0xCC});
    a.align(16);
    a.label("broken");
    a.raw({0x33, 0xC0, 0x40, 0xF0, 0xF0, 0xF0});                                // xor eax, eax; inc eax; three lock prefixes
    a.align(16);
    a.label("strays");
    a.raw({0x33, 0xC0});
    a.call("inside");
    a.ret();
    a.align(16);
    a.labels["inside"] = a.at("known") + 1;
    for (const char* name : {"callback", "inner", "text", "inside", "zeros", "broken", "strays"}) { m.data.word(1); m.data.address(name); m.data.word(0); }
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"known", Start::Called}, {"callback", Start::Pointer}}));
    CHECK(m.translates());
}

// Pushed as an argument, and stored in an object. The number that follows no end is no function.
TEST_CASE(immediates) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"start"});
    a.label("start");
    a.push_label("thread");
    a.raw({0xC7, 0x41, 0x04}); a.address("handler");                            // mov dword ptr [ecx + 4], handler
    a.raw({0xB8}); a.address("inner");                                          // mov eax, inner
    a.label("inner");
    a.op(ZYDIS_MNEMONIC_ADD, {esp, imm(4)});
    a.ret();
    a.align(16);
    aligned(a, "thread", 1);
    aligned(a, "handler", 2);
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"start", Start::Called}, {"thread", Start::Pointer}, {"handler", Start::Pointer}}));
    CHECK(m.translates());
}

// The linker joined the constant data with the code: a vtable that an object is given, an array that a call goes through, and numbers that instructions read.
TEST_CASE(data_among_code) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"make", "dispatch", "constant"});
    a.label("make");
    a.raw({0xC7, 0x01}); a.address("vtable");                                   // mov dword ptr [ecx], vtable
    a.ret();
    a.align(16);
    a.label("dispatch");
    mov(a, eax, mem(esp, 4));
    a.raw({0xFF, 0x14, 0x85}); a.address("array");                              // call [eax * 4 + array]
    a.ret();
    a.align(16);
    a.label("constant");
    a.raw({0xD9, 0x05}); a.address("number");                                   // fld dword ptr [number]
    a.ret();
    a.align(16);
    words(a, "vtable", {"v0", "v1"});
    a.align(16);
    words(a, "array", {"h0"});
    a.align(16);
    a.label("number");
    a.raw({0x33, 0xC0, 0xC3, 0x40});                                            // xor eax, eax; ret, if it were code
    a.align(16);
    for (const char* name : {"v0", "v1", "h0"}) aligned(a, name, 1);
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"make", Start::Called}, {"dispatch", Start::Called}, {"constant", Start::Called}, {"v0", Start::Pointer}, {"v1", Start::Pointer},
        {"h0", Start::Pointer}}));
    CHECK(m.unit.is_data(m.at("vtable")) && m.unit.is_data(m.at("vtable.end") - 1) && m.unit.is_data(m.at("array")));
    CHECK(m.translates());
}

// Nothing names these. One is entered only through the gap, calls another and holds a callback; one that is not aligned begins as functions do. A text and numbers with no
// sense as code stay what they are.
TEST_CASE(gaps) {
    Made m;
    Asm& a = m.code;
    main_of(a, {});
    a.label("lost");
    a.push_label("callback");
    a.call("found");
    a.ret();
    a.align(16);
    aligned(a, "found", 1);
    aligned(a, "callback", 2);
    a.label("text");
    a.text("No function begins with this");
    a.align(16);
    a.label("numbers");
    for (const uint32_t v : {0x3F800000u, 0x40490FDBu, 0x00000000u, 0x42280000u}) a.word(v);
    a.raw({0xCC});
    a.align(16);
    a.label("last");
    a.ret();
    a.label("dense");                                                           // push ebp; mov ebp, esp; pop ebp; ret
    a.raw({0x55, 0x8B, 0xEC, 0x5D, 0xC3});
    a.label("denser");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.ret();
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"lost", Start::Gap}, {"found", Start::Called}, {"callback", Start::Pointer}, {"last", Start::Gap}, {"dense", Start::Gap}}));
    CHECK(m.translates());
}

// Neither search, when the configuration says so; and what it says is data is not looked at.
TEST_CASE(told_not_to) {
    for (int which = 0; which < 4; ++which) {
        Made m;
        Asm& a = m.code;
        main_of(a, {});
        aligned(a, "pointed", 1);
        aligned(a, "lost", 2);
        words(m.data, "table", {"pointed"});
        m.unit.options.pointers = which & 1;
        m.unit.options.gaps = which & 2;
        if (which == 3) m.unit.options.data.emplace_back(a.at("lost"), a.at("lost.end"));
        m.analyse();
        if (which == 0) CHECK(m.functions({{"main", Start::Entry}}));
        if (which == 1) CHECK(m.functions({{"main", Start::Entry}, {"pointed", Start::Pointer}}));
        if (which == 2) CHECK(m.functions({{"main", Start::Entry}, {"pointed", Start::Gap}, {"lost", Start::Gap}}));
        if (which == 3) CHECK(m.functions({{"main", Start::Entry}, {"pointed", Start::Pointer}}));
    }
}

TEST_MAIN_BEGIN
    RUN(vtable);
    RUN(single_words);
    RUN(immediates);
    RUN(data_among_code);
    RUN(gaps);
    RUN(told_not_to);
TEST_MAIN_END
