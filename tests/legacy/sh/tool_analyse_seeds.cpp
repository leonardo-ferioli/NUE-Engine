// Functions that nobody calls by name: in tables of addresses, handed over as an argument, entered by the processor, or simply lying there; and what must not be taken for one.
#include "analyse_support.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;
using Found = GuestFunction::Found;

static void text(Assembler& a, const char* t) {
    for (; *t; ++t) a.byte(uint8_t(*t));
    a.byte(0);
}
static void unknown(Assembler& a, uint32_t until) { while (a.here() < until) a.half(0xFFFF); }
static void leaf(Assembler& a, int instructions) {
    for (int k = 2; k < instructions; ++k) a.add(1, r0);
    a.rts(); a.nop();
}

TEST_CASE(a_table_of_addresses) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto f = a.label(), g = a.label(), h = a.label();
        a.rts(); a.nop();
        a.address(f); a.address(g); a.address(h);                // 04
        a.bind(f); leaf(a, 9);                                   // 10
        a.bind(g); a.rts(); a.mov(1, r0);                        // 22
        a.bind(h); a.rts(); a.mov(2, r0);                        // 26
        const Looked l = look(a.program("methods"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x10, 0x22, 0x26}));
        CHECK(l.need(b + 0x10).found == Found::pointer && l.need(b + 0x22).found == Found::pointer);
        CHECK_EQ(l.analysis.coverage[0].unknown, 12u);           // the table: nobody is known to read it
    }
}

TEST_CASE(texts_and_tables_are_no_functions) {
    for (Profile p : kBoth) {
        // Everything here decodes from the first byte to the last, on the SH-2 even the addresses: 0604 is mov.b r0,@(r0,r6), 41xx are shifts of r1. What says that they are data is what they look like.
        const uint32_t b = p == Profile::sh2 ? 0x06044000u : base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto message = a.label(), names = a.label();
        a.literal(message, r4); a.literal(names, r5); a.rts(); a.nop();
        a.pool();                                                // 08
        a.bind(message); text(a, "<3<3<3<3<3<");                 // 10
        leaf(a, 2);                                              // 1C
        unknown(a, b + 0x100);
        a.bind(names);
        for (uint32_t k = 0; k < 4; ++k) a.word(b + 0x110 + 8 * k);
        for (uint32_t k = 0; k < 4; ++k) text(a, "<3<3<3<");     // 110
        leaf(a, 8);                                              // 130
        const Looked l = look(a.program("texts"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00}));
        if (p == Profile::sh2) {                                 // the test is worth something: they do decode
            uint16_t word = 0;
            for (uint32_t at = b + 0x100; at < b + 0x140; at += 2) CHECK(l.program.read_half(0, at, &word) && isa::decode(at, word, p).valid());
        }
    }
}

TEST_CASE(an_address_that_is_loaded_from_is_data) {
    for (Profile p : kBoth) {
        Assembler a(base_of(p), p);
        a.function("main");
        const auto record = a.label();
        a.literal(record, r1); a.load(32, r1, r0); a.rts(); a.nop();
        a.pool();
        a.bind(record); leaf(a, 12);                             // numbers that happen to be good code
        const Looked l = look(a.program("record"));
        CHECK_CLEAN(l);
        CHECK_EQ(functions(l).size(), size_t(1));
    }
}

TEST_CASE(an_address_alone) {
    for (Profile p : kBoth) {
        // One address in a record of numbers: enough for a function that begins like one, not for any few words that decode.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto f = a.label(), g = a.label();
        a.rts(); a.nop();
        a.word(0x00030002); a.address(f); a.word(0x00050004); a.address(g); a.word(0x00070006);          // 04
        a.bind(f); a.push(r8); a.mov(r4, r8); a.mov(r8, r0); a.rts(); a.pop(r8);                          // 18
        a.bind(g); a.rts(); a.mov(1, r0);                        // 22
        const Looked l = look(a.program("alone"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x18}));
    }
}

TEST_CASE(callbacks) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto nothing = a.label(), work = a.label();
        a.literal(0xB0000000u, r1); a.literal(nothing, r4); a.jsr(r1); a.nop();
        a.literal(0xB0000000u, r1); a.literal(work, r4); a.jsr(r1); a.nop();
        a.rts(); a.nop();
        a.pool();
        a.half(0xFFFF); a.half(0xFFFF);
        a.bind(nothing); a.rts(); a.nop();                       // a callback that does nothing
        a.half(0xFFFF);
        a.bind(work); a.mov(0, r1); a.op(Op::stc_gbr, r0); leaf(a, 8);
        const Looked l = look(a.program("callbacks"));
        CHECK_CLEAN(l);
        CHECK(l.need(a.address_of(nothing)).found == Found::pointer);
        CHECK(l.need(a.address_of(work)).found == Found::pointer);
        CHECK_EQ(functions(l).size(), size_t(3));
    }
}

TEST_CASE(a_guess_that_is_wrong_leaves_nothing) {
    for (Profile p : kBoth) {
        // The first two addresses lead to code that calls something that is none: neither they nor what they call were ever there. The third is good.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto f = a.label(), g = a.label(), h = a.label(), none = a.label();
        a.rts(); a.nop();
        a.address(f); a.address(g); a.address(h);                // 04
        a.bind(f); a.bsr(none); a.nop(); leaf(a, 8);             // 10
        a.bind(g); a.bsr(f); a.nop(); leaf(a, 8);                // 24
        a.bind(none); a.half(0xFFFF);                            // 38
        a.bind(h); leaf(a, 8);                                   // 3A
        const Looked l = look(a.program("wrong"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x3A}));
        CHECK_EQ(l.analysis.coverage[0].code, 4u + 16u);
    }
}

TEST_CASE(functions_that_nobody_uses) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        a.rts(); a.nop();                                        // 00
        a.push(r14); a.push_pr(); a.mov(r4, r14); a.mov(r14, r0); a.pop_pr(); a.rts(); a.pop(r14);       // 04
        a.nop();                                                 // 12: padding
        a.mov(0, r5); a.push(r8); a.mov(r5, r8); a.rts(); a.pop(r8);                                      // 14: a constant ahead of the frame
        a.mov(1, r0); a.mov(2, r0); a.rts(); a.nop();            // 1E: nothing says that this is a function
        text(a, "abcdefg");                                      // 26
        a.push(r13); a.push(r14); a.push_pr(); a.mov(r4, r13); a.pop_pr(); a.pop(r14); a.rts(); a.pop(r13);                 // 2E: no jump before it, but a whole frame
        const Looked l = look(a.program("unused"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x04, 0x14, 0x2E}));
        CHECK(l.need(b + 0x04).found == Found::scan);
        CHECK_EQ(l.analysis.coverage[0].unknown, 2u + 8u + 8u);
    }
}

TEST_CASE(numbers_before_a_function) {
    for (Profile p : kBoth) {
        // Two constants that nobody is seen to read. Behind a return, and the first is a push of r8 if it is an instruction: but what a function begins with goes on, and this runs into the next function.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        a.rts(); a.nop();                                        // 00
        a.half(0x2F86); a.half(0x7001);                          // 04
        a.function("next");                                      // 08
        a.mov(1, r0); a.rts(); a.nop();
        const Looked l = look(a.program("numbers"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x08}));
        CHECK_EQ(l.analysis.coverage[0].unknown, 4u);
    }
}

TEST_CASE(handlers_of_the_sh4) {
    const uint32_t b = base_of(Profile::sh4), vbr = b + 0x20;
    Assembler a(b, Profile::sh4);
    a.function("main");
    a.literal(vbr, r0); a.op(Op::ldc_vbr, 0, r0); a.rts(); a.nop();
    a.pool();
    unknown(a, vbr + 0x100);
    a.op(Op::stc_spc, r0); a.rte(); a.nop();                     // exceptions
    unknown(a, vbr + 0x600);
    a.mov(1, r0); a.rte(); a.nop();                              // interrupts. Nothing at 0x400: this program has no use for it
    const Looked l = look(a.program("vectors"));
    CHECK_CLEAN(l);
    CHECK_LIST(functions(l), (std::vector<uint32_t>{b, vbr + 0x100, vbr + 0x600}));
    CHECK(l.need(vbr + 0x100).found == Found::vector && l.need(vbr + 0x600).found == Found::vector);
}

TEST_CASE(handlers_of_the_sh2) {
    const uint32_t b = base_of(Profile::sh2), vbr = b + 0x100;
    Assembler a(b, Profile::sh2);
    a.function("main");
    a.literal(vbr + kUncached, r0); a.op(Op::ldc_vbr, 0, r0); a.rts(); a.nop();
    a.pool();
    unknown(a, vbr);
    const auto one = a.label(), two = a.label(), stack = a.label();
    for (unsigned n = 0; n < 128; ++n) {
        if (n == 4) a.address(one);
        else if (n == 64) a.address(two);
        else if (n == 1) a.address(stack);                       // the second word is a stack pointer
        else a.word(0);
    }
    a.bind(one); a.rte(); a.nop();
    a.bind(two); a.mov(1, r0); a.rte(); a.nop();
    a.bind(stack); a.rte(); a.nop();
    const Looked l = look(a.program("vectors"));
    CHECK_CLEAN(l);
    CHECK_LIST(functions(l), (std::vector<uint32_t>{b, a.address_of(one), a.address_of(two)}));
    CHECK(l.need(a.address_of(one)).found == Found::vector);
}

TEST_CASE(addresses_that_the_code_computes) {
    for (Profile p : kBoth) {
        // Code that runs wherever it is loaded: the function is so far from here.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto here = a.label();
        a.literal(8u, r5); a.mova(here); a.add(r0, r5); a.rts(); a.mov(r5, r0);           // 00
        a.pool();                                                // 0C
        a.bind(here); a.word(0xFFFFFFFFu); a.word(0xFFFFFFFFu);  // 10
        leaf(a, 8);                                              // 18
        const Looked l = look(a.program("pic"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x18}));
    }
}

TEST_CASE(addresses_that_are_returned_to) {
    for (Profile p : kBoth) {
        // A task that ends goes back into its scheduler by an address that it puts in PR: into the middle of a function, and to code that nothing else leads to.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("scheduler");
        a.mov(1, r0); a.mov(2, r0);                              // 00
        a.mov(3, r0); a.rts(); a.nop();                          // 04
        a.function("ends");                                      // 0A
        a.literal(b + 0x04, r1); a.op(Op::lds_pr, 0, r1); a.rts(); a.nop();
        a.function("stops");                                     // 12
        a.literal(b + 0x24, r1); a.push(r1); a.pop_pr(); a.rts(); a.nop();
        a.pool();                                                // 1C
        a.mov(4, r0); a.rts(); a.nop();                          // 24
        const Looked l = look(a.program("tasks"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x0A, 0x12, 0x24}));
        CHECK_LIST(labels(l.need(b)), from(b, {0x04}));
    }
}

TEST_CASE(addresses_in_the_middle_of_a_function) {
    for (Profile p : kBoth) {
        // Two entries of a table that nobody understands name places in code that is known: behind a return a function begins, elsewhere the function gets a label.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        const auto x = a.label(), y = a.label();
        a.tst(r4, r4); a.bt(y);                                  // 00
        a.mov(1, r0);
        a.bind(x); a.mov(2, r0); a.rts(); a.nop();               // 06
        a.bind(y); a.mov(3, r0); a.rts(); a.nop();               // 0C
        a.half(0xFFFF);
        a.address(x); a.address(y);                              // 14
        const Looked l = look(a.program("middle"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x0C}));
        CHECK_LIST(labels(l.need(b)), from(b, {0x06}));
        CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x0C}));
    }
}

TEST_MAIN_BEGIN
    RUN(a_table_of_addresses);
    RUN(texts_and_tables_are_no_functions);
    RUN(an_address_that_is_loaded_from_is_data);
    RUN(an_address_alone);
    RUN(callbacks);
    RUN(a_guess_that_is_wrong_leaves_nothing);
    RUN(functions_that_nobody_uses);
    RUN(numbers_before_a_function);
    RUN(handlers_of_the_sh4);
    RUN(handlers_of_the_sh2);
    RUN(addresses_that_the_code_computes);
    RUN(addresses_that_are_returned_to);
    RUN(addresses_in_the_middle_of_a_function);
TEST_MAIN_END
