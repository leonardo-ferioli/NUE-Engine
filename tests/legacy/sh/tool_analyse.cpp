// The analysis of a flat image: what is code, where functions begin and go on, which bytes the translation is made from, and what is a problem. Expected addresses are counted by hand, beside the code in
// analyse_programs.hpp. Jump tables, guesses and labels have tests of their own (tool_analyse_tables, _seeds, _labels).
#include "analyse_programs.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;
using Found = GuestFunction::Found;

TEST_CASE(the_first_guest) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(first_guest(p));
        CHECK_CLEAN(l);
        CHECK_EQ(l.program.sections[0].bytes.size(), size_t(0x6C));
        CHECK_LIST(functions(l), from(b, {0x00, 0x0E, 0x12, 0x28, 0x52, 0x60}));

        const GuestFunction &sum = l.need(b), &twice = l.need(b + 0x0E), &calls = l.need(b + 0x12), &pick = l.need(b + 0x28), &intoslot = l.need(b + 0x52), &latch = l.need(b + 0x60);
        CHECK(sum.found == Found::entry && twice.found == Found::call && calls.found == Found::known);
        CHECK(sum.name == "sum" && twice.name.empty() && pick.name == "pick");
        CHECK_LIST(blocks(sum), from(b, {0x00, 0x0E}));
        CHECK_LIST(labels(sum), from(b, {0x02}));
        CHECK_LIST(blocks(twice), from(b, {0x0E, 0x12}));
        CHECK(twice.labels.empty());

        CHECK_LIST(blocks(calls), from(b, {0x12, 0x24}));
        CHECK_LIST(labels(calls), from(b, {0x1A}));
        CHECK_EQ(calls.targets.size(), size_t(1));
        CHECK_EQ(target_of(calls, b + 0x16), b + 0x0E);          // the slot sets r1 to 0 after the call has read it

        CHECK_LIST(blocks(pick), from(b, {0x28, 0x3C, 0x42, 0x46, 0x46, 0x4A, 0x4A, 0x4E, 0x4E, 0x52}));
        CHECK_LIST(labels(pick), from(b, {0x42, 0x46, 0x4A, 0x4E}));
        CHECK_EQ(pick.tables.size(), size_t(1));
        if (const JumpTable* t = l.table(b + 0x38)) {
            CHECK_EQ(t->table, b + 0x3C);
            CHECK_LIST(t->targets, from(b, {0x42, 0x46, 0x4A}));
            CHECK(t->outside.empty() && !t->open && t->view == 0);
        } else CHECK(!"the switch was found");

        // The branch into the slot: the instruction at 58 ends one block and begins another, which goes on.
        CHECK_LIST(blocks(intoslot), from(b, {0x52, 0x5A, 0x58, 0x60}));
        CHECK_LIST(labels(intoslot), from(b, {0x58, 0x5C}));
        CHECK_LIST(blocks(latch), from(b, {0x60, 0x68}));
        CHECK(latch.labels.empty());

        CHECK_EQ(l.analysis.used.size(), size_t(1));
        CHECK_LIST(ranges(l.analysis.used[0]), from(b, {0x00, 0x6C}));
        const Analysis::Coverage& c = l.analysis.coverage[0];
        CHECK_EQ(c.code, 94u);
        CHECK_EQ(c.literals, 8u);
        CHECK_EQ(c.tables, 6u);
        CHECK_EQ(c.unknown, 0u);
        CHECK(l.analysis.changing_literals.empty());
    }
}

TEST_CASE(what_an_address_means) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(first_guest(p));
        const GuestFunction* twice = l.at(b + 0x0E);
        CHECK(twice && l.analysis.resolve(l.program, 0, b + 0x0E) == twice);
        CHECK(l.analysis.resolve(l.program, 0, b + 0x0E + kUncached) == twice);
        CHECK(l.analysis.resolve(l.program, 0, b + 0x10) == nullptr);
        CHECK(l.analysis.resolve(l.program, 0, 0) == nullptr);
        CHECK_EQ(recomp::code_address(l.program, 0, b + 0x6A + kUncached), b + 0x6A);
        CHECK_EQ(recomp::code_address(l.program, 0, b + 0x6C + kUncached), b + 0x6C + kUncached);          // behind the section
        if (p == Profile::sh4) {
            CHECK_EQ(recomp::code_address(l.program, 0, 0x0C010002), 0x8C010002u);
            CHECK_EQ(recomp::code_address(l.program, 0, 0xEC010002), 0xEC010002u);        // not a view of the memory
        }
    }
}

TEST_CASE(a_call_kept_in_a_register) {
    for (Profile p : kBoth) {
        // The address is loaded once, and used behind a call and in another block.
        Assembler a(base_of(p), p);
        a.function("main");
        const auto f = a.label(), g = a.label(), end = a.label();
        a.push(r13); a.push_pr();
        a.literal(f, r13);
        const uint32_t first = a.here();
        a.jsr(r13); a.mov(1, r4);
        a.bsr(g); a.nop();
        a.tst(r0, r0); a.bt(end);
        const uint32_t second = a.here();
        a.jsr(r13); a.mov(2, r4);
        a.bind(end);
        a.pop_pr(); a.rts(); a.pop(r13);
        a.pool();
        a.bind(f); a.rts(); a.add(1, r4);
        a.bind(g); a.rts(); a.mov(0, r0);
        const Program program = a.program("kept");
        const Looked l = look(program);
        CHECK_CLEAN(l);
        const GuestFunction& main = l.need(base_of(p));
        CHECK_EQ(target_of(main, first), a.address_of(f));
        CHECK_EQ(target_of(main, second), a.address_of(f));
        CHECK_LIST(functions(l), (std::vector<uint32_t>{base_of(p), a.address_of(f), a.address_of(g)}));
        CHECK(l.need(a.address_of(f)).found == Found::call);
    }
}

TEST_CASE(a_register_that_a_call_destroys) {
    for (Profile p : kBoth) {
        Assembler a(base_of(p), p);
        a.function("main");
        const auto f = a.label();
        a.literal(f, r1);
        a.jsr(r1); a.nop();
        const uint32_t second = a.here();
        a.jsr(r1); a.nop();                                      // whatever f left there
        a.rts(); a.nop();
        a.pool();
        a.bind(f); a.rts(); a.nop();
        const Looked l = look(a.program("lost"));
        CHECK_CLEAN(l);
        CHECK_EQ(l.need(base_of(p)).targets.count(second), size_t(0));
        CHECK_EQ(functions(l).size(), size_t(2));
    }
}

TEST_CASE(calls_that_count_from_where_they_are) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");                                      // 00
        a.literal(0x0A, r0);
        a.op(Op::bsrf, 0, r0); a.nop();                          // 02: to 02 + 4 + 0A
        a.rts(); a.nop();
        a.pool();                                                // 0C
        a.rts(); a.mov(1, r0);                                   // 10
        const Looked l = look(a.program("bsrf"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x10}));
        CHECK_EQ(target_of(l.need(b), b + 0x02), b + 0x10);
        CHECK_LIST(labels(l.need(b)), from(b, {0x06}));
    }
}

TEST_CASE(far_jumps) {
    for (Profile p : kBoth) {
        // `jmp` to a literal is a branch that goes further than `bra`: inside the function, or into another one, here through the view without the cache.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        const auto near_end = a.label();
        a.function("main");                                      // 00
        a.tst(r4, r4); a.bt(near_end);
        a.literal(b + 0x18, r1); a.jmp(r1); a.nop();             // 06
        a.bind(near_end);                                        // 0A
        a.literal(b + 0x1C + kUncached, r1); a.jmp(r1); a.nop(); // 0C
        a.pool();                                                // 10
        a.rts(); a.mov(1, r0);                                   // 18
        a.function("other");                                     // 1C
        a.rts(); a.mov(2, r0);
        const Looked l = look(a.program("far"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x1C}));
        const GuestFunction& main = l.need(b);
        CHECK_EQ(target_of(main, b + 0x06), b + 0x18);
        CHECK_LIST(labels(main), from(b, {0x0A, 0x18}));
        CHECK_EQ(target_of(main, b + 0x0C), b + 0x1C + kUncached);                        // as the register has it
        CHECK(l.analysis.resolve(l.program, 0, target_of(main, b + 0x0C)) == l.at(b + 0x1C));
        CHECK(main.tables.empty());
    }
}

TEST_CASE(a_function_that_ends_with_another) {
    for (Profile p : kBoth) {
        // The last call of a function is a jump. What it goes to has a frame of its own, so it is a function, although nobody calls it.
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        const auto next = a.label();
        a.function("main");                                      // 00
        a.literal(next, r1); a.jmp(r1); a.mov(1, r4);
        a.pool();                                                // 08
        a.bind(next);                                            // 0C
        a.push(r8); a.mov(r4, r8); a.mov(r8, r0); a.rts(); a.pop(r8);
        const Looked l = look(a.program("last"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x0C}));
        CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x06}));
        CHECK(l.need(b + 0x0C).found == Found::tail);
        CHECK_EQ(target_of(l.need(b), b + 0x02), b + 0x0C);
    }
}

TEST_CASE(a_large_program) {
    for (Profile p : kBoth) {
        // As many functions as a game has, each with two calls, one of them kept in a register, and a switch. Only the first has a name. It is here for its size: whatever grows with the square of it would show.
        constexpr uint32_t kFunctions = 2000;
        Assembler a(base_of(p), p);
        a.function("main");
        std::vector<Assembler::Label> f;
        for (uint32_t k = 0; k < kFunctions; ++k) f.push_back(a.label());
        for (uint32_t k = 0; k < kFunctions; ++k) {
            const auto other = a.label(), t = a.label();
            a.bind(f[k]);
            a.push(r13); a.push_pr();
            a.literal(f[(k * 7 + 3) % kFunctions], r13); a.literal(f[(k + 1) % kFunctions], r1);
            a.jsr(r1); a.mov(1, r4);
            a.jsr(r13); a.mov(2, r4);
            a.mov(3, r1); a.cmp_hs(r1, r0); a.bt(other);
            a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
            const uint32_t from_here = a.here() + 4;
            a.braf(r0); a.nop();
            a.align(4);
            a.bind(t);
            for (uint32_t c = 0; c < 3; ++c) a.half(uint16_t(a.address_of(t) + 6 + 4 * c - from_here));
            for (int c = 0; c < 3; ++c) { a.bra(other); a.mov(c, r0); }
            a.bind(other);
            a.pop_pr(); a.rts(); a.pop(r13);
            a.pool();
        }
        const Looked l = look(a.program("large"));
        CHECK_CLEAN(l);
        CHECK_EQ(l.analysis.functions.size(), size_t(kFunctions));
        size_t tables = 0, targets = 0;
        for (const GuestFunction& g : l.analysis.functions) { tables += g.tables.size(); targets += g.targets.size(); }
        CHECK_EQ(tables, size_t(kFunctions));
        CHECK_EQ(targets, size_t(2 * kFunctions));
        CHECK_EQ(l.analysis.coverage[0].tables, 6u * kFunctions);
        CHECK_EQ(l.analysis.coverage[0].literals, 8u * kFunctions);
    }
}

TEST_CASE(literals_that_the_program_writes) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(patched_literal(p));
        CHECK_CLEAN(l);
        CHECK_EQ(l.analysis.changing_literals.size(), size_t(1));
        CHECK(l.analysis.changing_literals.count({0, b + 0x14}) == 1);
        CHECK_LIST(ranges(l.analysis.used[0]), from(b, {0x00, 0x12}));                    // neither the padding nor the word that changes

        // What the configuration says, and all of them.
        SectionConfig s;
        s.changing_literals = {b + 0x08};
        CHECK_LIST(ranges(look(patched_literal(p), about("patched", s)).analysis.used[0]), from(b, {0x00, 0x08, 0x0C, 0x12}));
        s = {};
        s.literals_change = true;
        CHECK_LIST(ranges(look(patched_literal(p), about("patched", s)).analysis.used[0]), from(b, {0x00, 0x08, 0x0C, 0x12}));
    }
}

TEST_CASE(a_stub_that_is_patched_and_copied) {
    for (Profile p : kBoth) {
        // How programs put their handlers in place: the address of the real one goes in the literal of a stub, then the stub goes to where the processor enters it.
        const uint32_t b = base_of(p), to = b + 0x2000;
        Assembler a(b, p);
        a.function("install");                                   // 00
        a.literal(b + 0x14, r1); a.store(32, r4, r1); a.rts(); a.nop();
        a.pool();                                                // 08
        a.function("stub");                                      // 0C
        a.literal(0u, r0); a.jmp(r0); a.nop();
        a.pool();                                                // 14
        Program program = a.program("boot");
        const std::vector<uint8_t>& bytes = program.sections[0].bytes;
        program.sections.push_back({"handler", to, std::vector<uint8_t>(bytes.begin() + 0x0C, bytes.end()), true, false, {}});
        program.functions.push_back({"", 1, to, 0});
        Config config;
        config.copies.push_back({"handler", b + 0x0C, to, 0x0C});
        const Looked l = look(program, config);
        CHECK_CLEAN(l);
        CHECK(l.analysis.changing_literals == (std::set<std::pair<uint32_t, uint32_t>>{{0, b + 0x14}, {1, to + 0x08}}));
        CHECK_LIST(ranges(l.analysis.used[1]), from(to, {0x00, 0x06}));
    }
}

TEST_CASE(bytes_that_do_not_count) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Program program = first_guest(p);
        program.sections[0].ignored.push_back({b + 0x04, 4});
        SectionConfig s;
        s.ignored.push_back({b + 0x68, 2});
        const Looked l = look(program, about("guest", s));
        CHECK_LIST(ranges(l.analysis.used[0]), from(b, {0x00, 0x04, 0x08, 0x68, 0x6A, 0x6C}));
        CHECK_EQ(l.analysis.coverage[0].code, 94u);              // they are code all the same
    }
}

TEST_CASE(programs_that_share_addresses) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p), other = b + 0x1000;
        Assembler m(b, p), one(other, p), two(other, p);
        m.function("main");                                      // 00
        m.push_pr(); m.literal(other, r1); m.jsr(r1); m.nop(); m.pop_pr(); m.rts(); m.nop();
        one.mov(1, r0); one.rts(); one.nop();
        const auto loop = two.bound();
        two.dt(r4); two.bf(loop); two.rts(); two.mov(2, r0);
        Program program = m.program("main");
        program.sections.push_back({"one", other, one.bytes(), true, false, {}});
        program.sections.push_back({"two", other, two.bytes(), true, false, {}});
        const Looked l = look(program);
        CHECK_CLEAN(l);
        // The call could mean either: both begin a function there, and only the running program can tell which it is.
        CHECK_EQ(l.need(other, 1).blocks.size(), size_t(1));
        CHECK_LIST(blocks(l.need(other, 1)), from(other, {0, 6}));
        CHECK_LIST(blocks(l.need(other, 2)), from(other, {0, 8}));
        CHECK_EQ(l.analysis.by_address.at(other).size(), size_t(2));
        CHECK(l.analysis.resolve(l.program, 0, other) == nullptr);
        CHECK(l.analysis.resolve(l.program, l.analysis.by_address.at(other)[1], other) == l.at(other, 2));
        CHECK_EQ(l.analysis.used.size(), size_t(3));
        CHECK_LIST(ranges(l.analysis.used[2]), from(other, {0, 8}));

        program.sections[1].resident = true;                     // one of them is there from the start: that one is meant
        const Looked again = look(program);
        CHECK_CLEAN(again);
        CHECK(again.analysis.resolve(again.program, 0, other) == again.at(other, 1) && again.at(other, 1));
        CHECK(again.at(other, 2) == nullptr);
    }
}

TEST_CASE(calls_that_do_not_come_back) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(loose_ends(p));
        CHECK_CLEAN(l);
        const GuestFunction& main = l.need(b);
        // The text behind the second call decodes for a while. None of it is code, and that is no mistake of anybody's.
        CHECK_LIST(blocks(main), from(b, {0x00, 0x10, 0x10, 0x16}));
        CHECK_LIST((std::vector<uint32_t>(main.nowhere.begin(), main.nowhere.end())), from(b, {0x16}));
        CHECK_EQ(target_of(main, b + 0x12), 0xA0000000u);
        // jmp @r5: nobody knows, so it is a tail call through the table.
        CHECK(main.tables.empty());
        CHECK_EQ(main.targets.count(b + 0x0C), size_t(0));
        CHECK(l.at(b + 0x34) && l.at(b + 0x38));                 // the table of the first call
        CHECK_EQ(functions(l).size(), size_t(3));
    }
}

TEST_CASE(problems) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        {
            Assembler a(b, p);
            a.function("main");
            const auto l1 = a.label();
            a.mov(1, r0); a.bra(l1); a.rts(); a.bind(l1); a.rts(); a.nop();
            const Looked l = look(a.program("slot"));
            CHECK(l.complains(b, "a delayed jump in a delay slot"));
            CHECK_LIST(blocks(l.need(b)), from(b, {0, 2}));
            CHECK(l.need(b).nowhere.count(b + 2) == 1);
        }
        {
            Assembler a(b, p);
            a.function("main");
            a.mov(1, r0); a.half(0xFFFF);
            const Looked l = look(a.program("word"));
            CHECK(l.complains(b, "main runs into a word that is no instruction"));
        }
        {
            Assembler a(b, p);
            a.function("main");
            a.mov(1, r0);
            CHECK(look(a.program("end")).complains(b, "the end of its section"));
        }
        {
            // A function that is called and is none, and one that somebody named outside of everything.
            Assembler a(b, p);
            a.function("main");
            const auto f = a.label();
            a.bsr(f); a.nop(); a.rts(); a.nop();
            a.bind(f); a.half(0xFFFF);
            Program program = a.program("called");
            program.functions.push_back({"lost", 0, b + 0x100, 0});
            const Looked l = look(program);
            CHECK(l.complains(b + 8, "is no code"));
            CHECK(l.at(b + 8) == nullptr);
            CHECK(l.complains(b + 0x100, "lost"));
        }
        {
            Program program = first_guest(p);
            program.entry = 0x1000;
            CHECK(look(program).complains(0x1000, "entry point"));
        }
        {
            SectionConfig s;                                     // the same bytes, called no code: the call is somebody else's then, and a name there is a mistake
            s.not_code.push_back({b + 0x0E, 4});
            const Looked l = look(first_guest(p), about("guest", s));
            CHECK_CLEAN(l);
            CHECK(l.at(b + 0x0E) == nullptr);
            CHECK_EQ(l.analysis.coverage[0].unknown, 4u);
            s.not_code.push_back({b + 0x54, 2});
            CHECK(look(first_guest(p), about("guest", s)).complains(b + 0x52, "no code"));
        }
    }
}

TEST_MAIN_BEGIN
    RUN(the_first_guest);
    RUN(what_an_address_means);
    RUN(a_call_kept_in_a_register);
    RUN(a_register_that_a_call_destroys);
    RUN(calls_that_count_from_where_they_are);
    RUN(far_jumps);
    RUN(a_function_that_ends_with_another);
    RUN(a_large_program);
    RUN(literals_that_the_program_writes);
    RUN(a_stub_that_is_patched_and_copied);
    RUN(bytes_that_do_not_count);
    RUN(programs_that_share_addresses);
    RUN(calls_that_do_not_come_back);
    RUN(problems);
TEST_MAIN_END
