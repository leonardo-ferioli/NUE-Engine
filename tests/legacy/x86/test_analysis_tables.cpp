// The shapes of `switch`, each with the exact list of its targets, the bytes that are not code because of it, and the body of the function around it.
#include "analysis/program.hpp"

using namespace analysis_test;

// cmp; ja, and a fifth word that is an address too.
TEST_CASE(bound) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 3);
    a.jcc(kAbove, "other");
    a.label("jump");
    jump_table(a, kEax, "table");
    for (int n = 0; n < 4; ++n) block(a, "c" + std::to_string(n), 10 + n);
    block(a, "other", 99);
    a.label("choose.end");
    a.align(4);
    words(a, "table", {"c0", "c1", "c2", "c3"});
    a.address("main");
    m.analyse();
    CHECK(m.table("jump", {"c0", "c1", "c2", "c3"}, {{"table", "table.end"}}, true));
    CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}}));
    CHECK(m.body("choose", {{"choose", "choose.end"}}));
    CHECK(m.unit.is_data(m.at("table")) && m.unit.is_data(m.at("table.end") - 1) && !m.unit.is_data(m.at("table.end")));
    CHECK(m.says("choose", "case 0x") && m.says("choose", "X86_CALL_ADDRESS(t);"));
    CHECK(m.translates());
}

// jae leaves the number itself out; so does a je behind the ja.
TEST_CASE(bound_excluded) {
    for (const bool equal : {false, true}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"choose"});
        a.label("choose");
        mov(a, eax, mem(esp, 4));
        compare(a, kEax, 3);
        a.jcc(equal ? kAbove : kNotBelow, "other");
        if (equal) a.jcc(kZero, "other");
        a.label("jump");
        jump_table(a, kEax, "table");
        for (int n = 0; n < 3; ++n) block(a, "c" + std::to_string(n), 10 + n);
        block(a, "other", 99);
        a.label("choose.end");
        a.align(4);
        words(a, "table", {"c0", "c1", "c2"});
        a.address("main");
        m.analyse();
        CHECK(m.table("jump", {"c0", "c1", "c2"}, {{"table", "table.end"}}, true));
        CHECK(m.body("choose", {{"choose", "choose.end"}}));
        CHECK(m.translates());
    }
}

// The number that was compared travels through other registers, one case is picked out before the jump, and the good way is the one the branch takes.
TEST_CASE(copies) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 2);
    a.jcc(kBelowOrEqual, "good");
    block(a, "other", 99);
    a.label("good");
    mov(a, ecx, eax);
    compare(a, kEcx, 1);
    a.jcc(kZero, "c1");
    mov(a, edx, ecx);
    a.label("jump");
    jump_table(a, kEdx, "table");
    block(a, "c0", 10);
    block(a, "c1", 11);
    block(a, "c2", 12);
    a.label("choose.end");
    a.align(4);
    words(a, "table", {"c0", "c1", "c2"});
    a.address("main");
    m.analyse();
    CHECK(m.table("jump", {"c0", "c1", "c2"}, {{"table", "table.end"}}, true));
    CHECK(m.body("choose", {{"choose", "choose.end"}}));
    CHECK(m.translates());
}

// Cases that begin at 5: lea ecx, [eax - 5], or two comparisons and a displacement that stands five words before the table. And as code that was not optimised does it,
// with the number in memory.
TEST_CASE(moved_and_in_memory) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"moved", "between", "slow"});
    a.label("moved");
    mov(a, eax, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_LEA, {ecx, mem(eax, -5)});
    compare(a, kEcx, 1);
    a.jcc(kAbove, "other");
    a.label("moved.jump");
    jump_table(a, kEcx, "table");
    block(a, "c5", 15);
    block(a, "c6", 16);
    block(a, "other", 99);
    a.label("moved.end");
    a.align(16);
    a.label("between");
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 6);
    a.jcc(kAbove, "b.other");
    compare(a, kEax, 5);
    a.jcc(kBelow, "b.other");
    a.label("between.jump");
    jump_table(a, kEax, "b.base");                                              // [eax * 4 + table - 20]
    block(a, "b5", 15);
    block(a, "b6", 16);
    block(a, "b.other", 99);
    a.label("between.end");
    a.align(16);
    a.label("slow");
    a.push(ebp);
    mov(a, ebp, esp);
    a.push(ecx);
    mov(a, eax, mem(ebp, 8));
    mov(a, mem(ebp, -4), eax);
    a.op(ZYDIS_MNEMONIC_CMP, {mem(ebp, -4), imm(1)});
    a.jcc(kAbove, "slow.other");
    mov(a, ecx, mem(ebp, -4));
    a.label("slow.jump");
    jump_table(a, kEcx, "slow.table");
    a.label("s0"); mov(a, eax, imm(1)); a.op(ZYDIS_MNEMONIC_LEAVE); a.ret();
    a.label("s1"); mov(a, eax, imm(2)); a.op(ZYDIS_MNEMONIC_LEAVE); a.ret();
    a.label("slow.other"); a.op(ZYDIS_MNEMONIC_LEAVE); a.ret();
    a.label("slow.end");
    a.align(4);
    words(a, "table", {"c5", "c6"});
    words(a, "slow.table", {"s0", "s1"});
    for (int n = 0; n < 5; ++n) a.address("main");                              // where 0 to 4 would look
    words(a, "b.table", {"b5", "b6"});
    a.address("main");
    a.labels["b.base"] = a.at("b.table") - 20;
    m.analyse();
    CHECK(m.table("moved.jump", {"c5", "c6"}, {{"table", "table.end"}}, true));
    CHECK(m.table("between.jump", {"b5", "b6"}, {{"b.table", "b.table.end"}}, true));
    CHECK(m.body("between", {{"between", "between.end"}}));
    CHECK(m.table("slow.jump", {"s0", "s1"}, {{"slow.table", "slow.table.end"}}, true));
    CHECK(m.body("moved", {{"moved", "moved.end"}}));
    CHECK(m.body("slow", {{"slow", "slow.end"}}));
    CHECK(m.translates());
}

// Case 0 never happens: the displacement stands one word before the table, where there is something else. A mask bounds the index.
TEST_CASE(first_is_missing) {
    for (const bool masked : {true, false}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"tail"});
        a.label("tail");
        mov(a, eax, mem(esp, 4));
        if (masked) a.raw({0x83, 0xE0, 0x03});                                  // and eax, 3
        a.label("jump");
        jump_table(a, kEax, "table.base");
        a.align(4, 0x90);
        a.label("table.base");
        a.raw({0x90, 0x90, 0x90, 0x90});
        words(a, "table", {"c1", "c2", "c3"});
        a.word(0x12345678);
        a.label("blocks");
        for (int n = 1; n < 4; ++n) block(a, "c" + std::to_string(n), n);
        a.label("blocks.end");
        a.labels["jump.end"] = a.at("jump") + 7;
        m.analyse();
        CHECK(m.table("jump", {"c1", "c2", "c3"}, {{"table", "table.end"}}, masked));
        CHECK(m.functions({{"main", Start::Entry}, {"tail", Start::Called}}));
        CHECK(m.body("tail", {{"tail", "jump.end"}, {"blocks", "blocks.end"}}));
        CHECK(m.translates());
    }
}

// Nothing says how long the table is: it ends where the next one begins, at an instruction, at a word that is no address, at the end of the section.
TEST_CASE(without_a_bound) {
    enum What { NextTable, Instruction, Number, Section, kCount };
    for (int what = 0; what < kCount; ++what) {
        Made m;
        Asm& a = m.code;
        if (what == NextTable) main_of(a, {"choose", "second"});
        else if (what == Instruction) main_of(a, {"choose", "strange"});
        else main_of(a, {"choose"});
        a.label("choose");
        mov(a, eax, mem(esp, 4));
        a.label("jump");
        jump_table(a, kEax, "table");
        for (int n = 0; n < 3; ++n) block(a, "c" + std::to_string(n), 10 + n);
        a.label("choose.end");
        if (what == NextTable) {
            a.align(16);
            a.label("second");
            mov(a, ecx, mem(esp, 4));
            compare(a, kEcx, 1);
            a.jcc(kAbove, "s1");
            a.label("second.jump");
            jump_table(a, kEcx, "second.table");
            block(a, "s0", 1);
            block(a, "s1", 2);
        }
        a.align(4);
        words(a, "table", {"c0", "c1", "c2"});
        if (what == NextTable) words(a, "second.table", {"s0", "s1"});
        if (what == Instruction) {
            a.label("strange");                                                 // adc [eax], dl; add [eax], eax: as a word 0x00011010, the address of this very program
            a.raw({0x10, 0x10, 0x01, 0x00, 0xC3});
        }
        if (what == Number) a.word(0x00200000);
        m.analyse();
        CHECK(m.table("jump", {"c0", "c1", "c2"}, {{"table", "table.end"}}, false));
        CHECK(m.body("choose", {{"choose", "choose.end"}}));
        if (what == NextTable) {
            CHECK(m.table("second.jump", {"s0", "s1"}, {{"second.table", "second.table.end"}}, true));
            CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}, {"second", Start::Called}}));
        }
        if (what == Instruction) CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}, {"strange", Start::Called}}));
        CHECK(m.translates());
    }
}

// neg ecx: the table ends at its base, which is its first entry.
TEST_CASE(negated) {
    for (const bool bounded : {true, false}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"unwind"});
        a.label("unwind");
        mov(a, ecx, mem(esp, 4));
        if (bounded) { compare(a, kEcx, 4); a.jcc(kNotBelow, "c0"); }
        a.op(ZYDIS_MNEMONIC_NEG, {ecx});
        a.label("jump");
        jump_table(a, kEcx, "table.base");
        for (int n = 0; n < 4; ++n) block(a, "c" + std::to_string(n), n);
        a.label("unwind.end");
        a.align(4);
        if (bounded) a.address("main");                                         // not of this table
        else a.word(0x12345678);
        words(a, "table", {"c3", "c2", "c1", "c0"});
        a.word(0x12345678);
        a.labels["table.base"] = a.at("table.end") - 4;
        m.analyse();
        CHECK(m.table("jump", {"c0", "c1", "c2", "c3"}, {{"table", "table.end"}}, bounded));
        CHECK(m.body("unwind", {{"unwind", "unwind.end"}}));
        CHECK(m.translates());
    }
}

// The same without a neg: the index is what was too small, less four. Then without anything that says so.
TEST_CASE(below_zero) {
    for (const bool bounded : {true, false}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"copy"});
        a.label("copy");
        mov(a, ecx, mem(esp, 4));
        if (bounded) {
            a.raw({0x83, 0xE9, 0x04});                                          // sub ecx, 4
            a.jcc(kBelow, "small");
            block(a, "large", 77);
        }
        a.label("small");
        a.label("jump");
        jump_table(a, kEcx, "table.end");
        a.label("jump.end");
        a.align(4, 0x90);
        if (bounded) a.address("main");
        words(a, "table", {"c0", "c1", "c2", "c3"});
        a.label("blocks");
        for (int n = 0; n < 4; ++n) block(a, "c" + std::to_string(n), n);
        a.label("blocks.end");
        m.analyse();
        if (bounded) CHECK(m.table("jump", {"c0", "c1", "c2", "c3"}, {{"table", "table.end"}}, true));
        else CHECK(m.table("jump", {"c3", "c2", "c1", "c0"}, {{"table", "table.end"}}, false));
        CHECK(m.body("copy", {{"copy", "jump.end"}, {"blocks", "blocks.end"}}));
        CHECK(m.translates());
    }
}

// Seven cases that go to three places: a table of bytes chooses in the table of addresses. As movzx and as older compilers wrote it; with and without a bound.
TEST_CASE(two_levels) {
    for (int form = 0; form < 4; ++form) {
        const bool older = form & 1, bounded = !(form & 2);
        Made m;
        Asm& a = m.code;
        main_of(a, {"choose"});
        a.label("choose");
        mov(a, eax, mem(esp, 4));
        if (bounded) { compare(a, kEax, 6); a.jcc(kAbove, "c2"); }
        if (older) a.raw({0x33, 0xC9, 0x8A, 0x88});                             // xor ecx, ecx; mov cl, [eax + bytes]
        else a.raw({0x0F, 0xB6, 0x88});                                         // movzx ecx, byte ptr [eax + bytes]
        a.address("bytes");
        a.label("jump");
        jump_table(a, kEcx, "table");
        for (int n = 0; n < 3; ++n) block(a, "c" + std::to_string(n), 10 + n);
        a.label("choose.end");
        a.align(4);
        words(a, "table", {"c0", "c1", "c2"});
        a.label("bytes");
        a.raw({0, 2, 1, 2, 2, 0, 2});
        a.label("bytes.end");
        a.align(16);
        m.analyse();
        CHECK(m.table("jump", {"c0", "c1", "c2"}, {{"table", "bytes.end"}}, bounded));
        CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}}));
        CHECK(m.body("choose", {{"choose", "choose.end"}}));
        CHECK(m.translates());
    }
}

// and ecx, 3; neg ecx; add ecx, end; jmp ecx: back from `end` over movsd, one byte each. With an instruction of two bytes in the way it is no such run.
TEST_CASE(run_of_instructions) {
    for (const bool good : {true, false}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"copy"});
        a.label("copy");
        mov(a, ecx, mem(esp, 4));
        a.raw({0x83, 0xE1, 0x03, 0xF7, 0xD9, 0x81, 0xC1});                      // and ecx, 3; neg ecx; add ecx, imm32
        a.address("last");
        a.label("jump");
        a.raw({0xFF, 0xE1});
        a.label("r3"); if (good) a.raw({0xA5}); else a.raw({0x33});             // xor eax, [ebp - 0x5B]: 33 45 A5
        a.label("r2"); if (good) a.raw({0xA5}); else a.raw({0x45});
        a.label("r1"); a.raw({0xA5});
        a.label("last");
        a.ret();
        a.label("copy.end");
        a.align(16);
        m.analyse();
        if (good) {
            CHECK(m.table("jump", {"last", "r1", "r2", "r3"}, {}, true));
            CHECK(m.body("copy", {{"copy", "copy.end"}}));
        } else {
            CHECK(m.unit.jump_tables.empty());
            CHECK(m.body("copy", {{"copy", "r3"}}));
        }
        CHECK(m.functions({{"main", Start::Entry}, {"copy", Start::Called}}));
        CHECK(m.translates());
    }
}

// mov eax, [eax * 4 + table]; jmp eax.
TEST_CASE(loaded_first) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 1);
    a.jcc(kAbove, "c1");
    a.raw({0x8B, 0x04, 0x85});
    a.address("table");
    a.label("jump");
    a.raw({0xFF, 0xE0});
    block(a, "c0", 10);
    block(a, "c1", 11);
    a.label("choose.end");
    a.align(4);
    words(a, "table", {"c0", "c1"});
    a.address("main");
    m.analyse();
    CHECK(m.table("jump", {"c0", "c1"}, {{"table", "table.end"}}, true));
    CHECK(m.body("choose", {{"choose", "choose.end"}}));
    CHECK(m.translates());
}

// Somebody jumps to the jump without having been compared: the comparison proves nothing, and the third entry counts.
TEST_CASE(second_way_in) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_CMP, {mem(esp, 8), imm(0)});
    a.jcc(kNotZero, "second");
    compare(a, kEax, 1);
    a.jcc(kAbove, "c1");
    a.label("jump");
    jump_table(a, kEax, "table");
    a.label("second");
    mov(a, eax, imm(2));
    a.jmp("jump");
    for (int n = 0; n < 3; ++n) block(a, "c" + std::to_string(n), 10 + n);
    a.label("choose.end");
    a.align(4);
    words(a, "table", {"c0", "c1", "c2"});
    a.word(0x12345678);
    m.analyse();
    CHECK(m.table("jump", {"c0", "c1", "c2"}, {{"table", "table.end"}}, false));
    CHECK(m.body("choose", {{"choose", "choose.end"}}));
    CHECK(m.translates());
}

// A table that lies with the data. Its entries are places in the function: a switch. Or they are functions: then the jump is a call through a pointer, and stays one.
TEST_CASE(in_data) {
    for (const bool handlers : {false, true}) {
        Made m;
        m.constant = !handlers;
        Asm& a = m.code;
        main_of(a, {"choose"});
        a.label("choose");
        mov(a, eax, mem(esp, 4));
        compare(a, kEax, 1);
        a.jcc(kAbove, "other");
        a.label("jump");
        jump_table(a, kEax, "table");
        if (!handlers) { block(a, "c0", 10); block(a, "c1", 11); }
        block(a, "other", 99);
        a.label("choose.end");
        a.align(16);
        if (handlers) { block(a, "c0", 10); a.align(16); block(a, "c1", 11); a.align(16); }
        words(m.data, "table", {"c0", "c1"});
        m.data.word(7);
        m.analyse();
        CHECK(m.body("choose", {{"choose", "choose.end"}}));
        if (handlers) {
            CHECK(m.unit.jump_tables.empty());
            CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}, {"c0", Start::Pointer}, {"c1", Start::Pointer}}));
            CHECK(!m.says("choose", "switch"));
        } else {
            CHECK(m.table("jump", {"c0", "c1"}, {{"table", "table.end"}}, true));
            CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}}));       // two addresses in a row, and no functions
        }
        CHECK(m.translates());
    }
}

// What the configuration says of a jump counts, whatever stands there.
TEST_CASE(configured) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    a.label("jump");
    jump_table(a, kEax, "table");
    a.label("jump.end");
    for (int n = 0; n < 3; ++n) block(a, "c" + std::to_string(n), 10 + n);
    a.label("c2.end");
    a.align(4);
    words(a, "table", {"c0", "c1", "c2"});
    JumpTable t;
    t.at = a.at("jump");
    t.targets = {a.at("c2"), a.at("c0")};
    t.bytes = {{a.at("table"), a.at("table.end")}};
    m.unit.options.jump_tables[t.at] = t;
    JumpTable nowhere;
    nowhere.at = a.at("main");
    m.unit.options.jump_tables[nowhere.at] = nowhere;
    m.analyse();
    CHECK(m.table("jump", {"c2", "c0"}, {{"table", "table.end"}}, true));
    CHECK(m.body("choose", {{"choose", "c1"}, {"c2", "c2.end"}}));
    CHECK(m.unit.is_data(m.at("table")));
    CHECK_EQ(m.unit.problems.size(), size_t(1));
    CHECK(m.unit.problems[0].find("00011000: [[jump_table]]") == 0);
}

TEST_MAIN_BEGIN
    RUN(bound);
    RUN(bound_excluded);
    RUN(copies);
    RUN(moved_and_in_memory);
    RUN(first_is_missing);
    RUN(without_a_bound);
    RUN(negated);
    RUN(below_zero);
    RUN(two_levels);
    RUN(run_of_instructions);
    RUN(loaded_first);
    RUN(second_way_in);
    RUN(in_data);
    RUN(configured);
TEST_MAIN_END
