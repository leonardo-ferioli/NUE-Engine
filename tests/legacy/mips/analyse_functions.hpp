// Where functions begin and end, in images without a name in them: what each test expects are the places where the assembler was told that a function begins.
#pragma once

#include "analyse_support.hpp"

namespace nue::legacy::mips::test {

inline void check_pick(const Result& r, const Everything& e) {
    const GuestFunction* g = nullptr;
    for (const GuestFunction& f : r.analysis.functions) if (f.section == 0 && e.jump - f.address < f.size) g = &f;
    CHECK(g && g->tables.size() == 1);
    if (!g || g->tables.size() != 1) return;
    CHECK_EQ(g->tables[0].jump, e.jump);
    CHECK_EQ(g->tables[0].table, e.table);
    CHECK(g->tables[0].targets == e.targets);
}

// The aim of it all: without symbols and relocations comes out what comes out with them. From the entry point alone: calls, an address handed over with lui and addiu, words in data, and a function that
// nothing mentions.
TEST_CASE(stripped_like_named) {
    for (const Profile profile : kProfiles) {
        const Everything e = everything(profile);
        const Program apart = with_data_apart(e);
        const Result named = run_analysis(e.program);
        CHECK(as_assembled(named, e.program));
        check_pick(named, e);
        for (const Program& p : {e.program, apart}) {
            const Result bare = run_analysis(stripped(p));
            CHECK(as_assembled(bare, e.program));
            check_pick(bare, e);
            CHECK(same(named.analysis, bare.analysis));
            Program only_names = p;                                        // sizes unknown, no relocations
            only_names.relocations.clear();
            for (ProgramSymbol& s : only_names.symbols) s.size = 0;
            CHECK(same(named.analysis, run_analysis(only_names).analysis));
        }
        CHECK(same(named.analysis, run_analysis(apart).analysis));
        for (const GuestFunction& g : named.analysis.functions) CHECK(!g.name.empty());
        const GuestFunction* entry = named.function(e.program.entry);
        CHECK(entry && entry->name == "main" && !entry->leaves_by_pointer);
        for (const auto& [address, list] : named.analysis.by_address) for (size_t n : list) CHECK_EQ(named.analysis.functions[n].address, address);
    }
}

// The places where control can enter a function, all of them and nothing else.
TEST_CASE(labels) {
    Assembler a(0x80010000);
    const auto f = a.label(), out = a.label(), back = a.label(), into_slot = a.label();
    std::set<uint32_t> expected;
    const auto here = [&] { expected.insert(a.here()); };
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp);
    a.jal(f); a.nop(); here();                                             // after a call
    a.jalr(v0); a.nop(); here();
    a.bltzal(v0, f); a.nop(); here();                                      // it goes on there with and without the call
    a.syscall(); here();
    a.break_(7); here();
    a.bind(back); here(); a.addiu(s0, s0, 1);
    a.beq(s0, zero, out);
    a.bind(into_slot); here(); a.addiu(v0, v0, 1);                          // a slot that something jumps to
    a.bne(v0, zero, back); a.nop();
    a.bne(a0, zero, into_slot); a.nop();
    a.bind(out); here(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("f");
    a.bind(f); a.jr(ra); a.nop();
    const Program p = a.program(Profile::r3000a, "labels");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(0x80010000);
    CHECK(g && g->labels == expected);
    CHECK(r.function(a.address_of(f)) && r.function(a.address_of(f))->labels.empty());
}

// Two entries into one body: the first function ends where the second begins and goes on there.
TEST_CASE(fall_through) {
    Assembler a(0x80010000);
    const auto bzero = a.label(), fill = a.label(), loop = a.label(), out = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp);
    a.jal(bzero); a.nop(); a.jal(fill); a.nop();
    a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("bzero");
    a.bind(bzero); a.move(a2, a1); a.move(a1, zero);
    a.function("fill");
    a.bind(fill); a.beq(a2, zero, out); a.nop();
    a.bind(loop); a.addiu(a2, a2, -1); a.sb(a1, 0, a0); a.bne(a2, zero, loop); a.addiu(a0, a0, 1);
    a.bind(out); a.jr(ra); a.nop();
    const Program p = a.program(Profile::r3000a, "fall");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    CHECK_EQ(r.size(a.address_of(bzero)), 8u);
}

// A jump into the middle of another function: a function begins there, and the pieces cover the code without overlapping.
TEST_CASE(shared_tail) {
    Assembler a(0x80010000);
    const auto first = a.label(), second = a.label(), tail = a.label(), x = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp);
    a.jal(first); a.nop(); a.jal(second); a.nop();
    a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("first");
    a.bind(first); a.beq(a0, zero, x); a.move(v0, zero);
    a.function("tail");
    a.bind(tail); a.addiu(v0, v0, 1);
    a.function("x");
    a.bind(x); a.jr(ra); a.nop();
    a.function("second");
    a.bind(second); a.j(tail); a.addiu(v0, zero, 5);
    const Program p = a.program(Profile::iop, "tail");
    CHECK(as_assembled(run_analysis(stripped(p)), p));
}

// `j` ahead: to the condition of a loop, which is in the function, and to another function once the frame is given back.
TEST_CASE(jumps_ahead) {
    Assembler a(0x80010000);
    const auto count = a.label(), body = a.label(), condition = a.label(), wrapper = a.label(), between = a.label(), other = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp);
    a.jal(count); a.nop(); a.jal(wrapper); a.nop();
    a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("count");
    a.bind(count); a.j(condition); a.move(v0, zero);
    a.bind(body); a.addiu(v0, v0, 1);
    a.bind(condition); a.bne(a0, v0, body); a.nop(); a.jr(ra); a.nop();
    a.function("wrapper");
    a.bind(wrapper); a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(count); a.nop();
    a.lw(ra, 16, sp); a.move(a0, v0); a.j(other); a.addiu(sp, sp, 24);
    a.function("between");                                                  // nor does main call this one: only `other` goes there
    a.bind(between); a.addiu(v0, zero, 1); a.jr(ra); a.nop();
    a.function("other");                                                    // only `wrapper` goes there
    a.bind(other); a.beq(a0, zero, between); a.nop(); a.addiu(v0, zero, 2); a.jr(ra); a.nop();
    const Program p = a.program(Profile::r3000a, "ahead");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(a.address_of(count));
    CHECK(g && g->labels == std::set<uint32_t>({a.address_of(body), a.address_of(condition)}));
}

// A call that does not come back is the last thing in its function. What follows belongs to somebody else: with a frame it is recognised at once, without one because it returns while the caller's frame is
// there, or when its address turns up.
TEST_CASE(after_a_call_that_does_not_return) {
    Assembler a(0x80010000);
    const auto fatal = a.label(), framed = a.label(), leaf = a.label(), waits = a.label(), again = a.label(), table = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(fatal); a.nop();
    a.function("framed");
    a.bind(framed); a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(fatal); a.addiu(a0, zero, 1);
    a.function("leaf");
    a.bind(leaf); a.addiu(v0, zero, 3); a.jr(ra); a.nop();
    a.function("last");                                                     // nobody mentions this one or the next
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(leaf); a.nop(); a.jal(fatal); a.addiu(a0, zero, 2);
    a.function("lonely");
    a.addiu(v0, a0, 4); a.jr(ra); a.nop();
    a.function("stops");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(fatal); a.addiu(a0, zero, 3);
    a.function("waits");                                                    // never returns: only its address tells
    a.bind(waits); a.addiu(v0, zero, 1); a.bind(again); a.b(again); a.nop();
    a.function("fatal");
    a.bind(fatal); a.b(fatal); a.nop();
    a.end_function();
    a.bind(table); a.pointer(framed); a.pointer(leaf); a.pointer(waits); a.word(0xFFFFFFFF);
    const Program p = a.program(Profile::r3000a, "fatal");
    CHECK(as_assembled(run_analysis(stripped(p)), p));
}

// `bal` to the next instruction asks where the code is; to somewhere else it is a call.
TEST_CASE(linking_branches) {
    Assembler a(0x80010000);
    const auto next = a.label(), f = a.label();
    a.function("main");
    a.move(t0, ra);
    a.bgezal(zero, next); a.nop();
    a.bind(next); a.addiu(v0, ra, 8);
    a.bgezal(zero, f); a.nop();
    const uint32_t site = a.here();
    a.move(ra, s0); a.jr(ra); a.nop();
    a.function("f");
    a.bind(f); a.jr(ra); a.addiu(v0, zero, 1);
    const Program p = a.program(Profile::r3000a, "bal");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(0x80010000);
    CHECK(g && g->labels == std::set<uint32_t>({a.address_of(next), site}));
}

// The return address in another register, by itself and over a call; and a jump that nothing explains.
TEST_CASE(jumps_through_registers) {
    Assembler a(0x80010000);
    const auto leaf = a.label(), over_call = a.label(), private_way = a.label(), strange = a.label(), known = a.label(), far_away = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp);
    a.jal(leaf); a.nop(); a.jal(over_call); a.nop(); a.jal(private_way); a.nop(); a.jal(strange); a.nop(); a.jal(known); a.nop();
    a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("leaf");
    a.bind(leaf); a.move(v1, ra); a.addiu(ra, zero, 5); a.addu(v0, ra, a0);
    const uint32_t first = a.here();
    a.jr(v1); a.nop();
    a.function("over_call");
    a.bind(over_call); a.addiu(sp, sp, -8); a.sw(s0, 0, sp); a.move(s0, ra); a.jal(leaf); a.nop(); a.move(ra, s0); a.move(t0, s0); a.lw(s0, 0, sp); a.nop();
    const uint32_t second = a.here();
    a.jr(t0); a.addiu(sp, sp, 8);
    a.function("private_way");                                              // t3 over a call: it knows that `leaf` does not touch it
    a.bind(private_way); a.move(t3, ra); a.jal(leaf); a.nop();
    const uint32_t fifth = a.here();
    a.jr(t3); a.nop();
    a.function("strange");
    a.bind(strange); a.lw(t0, 0, a0); a.nop();
    const uint32_t third = a.here();
    a.jr(t0); a.nop();
    a.function("known");
    a.bind(known); a.la(t0, far_away);
    const uint32_t fourth = a.here();
    a.jr(t0); a.nop();
    a.function("far_away");
    a.bind(far_away); a.jr(ra); a.addiu(v0, zero, 9);
    const Program p = a.program(Profile::r3000a, "registers");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(a.address_of(leaf));
    CHECK(g && g->returns == std::set<uint32_t>{first} && !g->leaves_by_pointer);
    g = r.function(a.address_of(over_call));
    CHECK(g && g->returns == std::set<uint32_t>{second} && !g->leaves_by_pointer);
    g = r.function(a.address_of(private_way));
    CHECK(g && g->returns == std::set<uint32_t>{fifth} && !g->leaves_by_pointer);
    g = r.function(a.address_of(strange));
    CHECK(g && g->pointer_jumps == std::set<uint32_t>{third} && g->leaves_by_pointer && g->tables.empty() && g->returns.empty());
    g = r.function(a.address_of(known));
    CHECK(g && g->pointer_jumps == std::set<uint32_t>{fourth} && g->leaves_by_pointer);
}

// A function whose size is known has parts that only an address in a register leads to: they are followed and get a label, or the emitter would leave them out.
TEST_CASE(landings) {
    Assembler a(0x80010000);
    const auto view = a.label(), one = a.label(), two = a.label(), text = a.label();
    a.function("through_a_view");
    a.la(t0, view); a.lui(t1, 0x2000); a.or_(t0, t0, t1); a.jr(t0); a.nop();
    a.bind(view); a.addiu(v0, zero, 1); a.jr(ra); a.nop();
    a.function("strange_switch");                                          // the table comes as an argument
    a.sll(t0, a0, 2); a.addu(t0, t0, a1); a.lw(t0, 0, t0); a.nop(); a.jr(t0); a.nop();
    a.bind(one); a.addiu(v0, zero, 1);                                      // runs on into the other one
    a.bind(two); a.addiu(v0, zero, 2); a.jr(ra); a.nop();
    a.function("with_a_text");
    a.la(v0, text); a.jr(ra); a.nop();
    a.bind(text); a.word(0xFFFFFFFF); a.word(0);
    a.end_function();
    a.pointer(one); a.pointer(two); a.word(0xFFFFFFFF);
    Program p = a.program(Profile::r3000a, "landings");
    p.relocations.clear();
    const Result r = run_analysis(p);
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(0x80010000);
    CHECK(g && g->unreached.empty() && g->labels == std::set<uint32_t>{a.address_of(view)});
    g = &r.analysis.functions[r.analysis.functions.size() > 1 ? 1 : 0];
    CHECK(g->unreached.empty() && g->pointer_jumps.size() == 1 && g->labels.count(a.address_of(one)) == 1 && g->labels.count(a.address_of(two)) == 1);
    g = &r.analysis.functions.back();
    CHECK(same_ranges(g->unreached, {{a.address_of(text), 8}}) && g->labels.empty());                   // no instruction: not followed, and no problem
}

// Overlays: two sections at one address, with functions of different sizes at the same places.
TEST_CASE(overlays) {
    constexpr uint32_t kBase = 0x80010000, kOverlay = 0x80200000, kInner = kOverlay + 0x40;
    Program p;
    {
        Assembler a(kBase);
        a.function("main");
        a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(kOverlay); a.nop(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
        p = a.program(Profile::r3000a, "overlays");
    }
    for (int n = 0; n < 2; ++n) {
        Assembler a(kOverlay);
        a.function(n ? "enter_b" : "enter_a");
        a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(kInner); a.nop();
        if (n) { a.jal(kInner); a.addiu(a0, zero, 1); }
        a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
        a.end_function();
        while (a.here() < kInner) a.nop();
        a.function(n ? "inner_b" : "inner_a");
        if (n) a.addiu(v0, zero, 1);
        a.jr(ra); a.nop();
        Program overlay = a.program(Profile::r3000a, "");
        overlay.sections[0].name = n ? ".b" : ".a";
        p.sections.push_back(overlay.sections[0]);
        for (ProgramSymbol s : overlay.symbols) { s.section = uint32_t(n) + 1; p.symbols.push_back(s); }
    }
    const Result named = run_analysis(p), bare = run_analysis(stripped(p));
    CHECK(as_assembled(named, p));
    CHECK(as_assembled(bare, p));
    CHECK(same(named.analysis, bare.analysis));
    if (!bare.function(kInner, 1) || !bare.function(kInner, 2) || !bare.function(kBase)) return;

    const Analysis& found = bare.analysis;
    CHECK(found.resolve(bare.index(kOverlay, 1), kInner) == bare.function(kInner, 1));                  // each its own
    CHECK(found.resolve(bare.index(kOverlay, 2), kInner) == bare.function(kInner, 2));
    CHECK(found.resolve(bare.index(kBase, 0), kInner) == nullptr);                                     // from outside nobody can tell
    CHECK(found.resolve(bare.index(kInner, 2), kBase) == bare.function(kBase));                        // always there
    CHECK(found.resolve(bare.index(kBase, 0), kBase + 4) == nullptr);
    CHECK_EQ(found.by_address.at(kInner).size(), 2u);
}

// An address that only a relocation gives: before it is data, so without the relocation nobody would believe it.
TEST_CASE(pointer_with_a_relocation) {
    Assembler a(0x80010000);
    const auto hidden = a.label();
    a.function("main");
    a.jr(ra); a.nop();
    a.end_function();
    a.word(0x12345678); a.word(0xFFFFFFFF);
    a.function("hidden");
    a.bind(hidden); a.addiu(v0, zero, 7); a.jr(ra); a.nop();
    a.end_function();
    a.word(0xFFFFFFFF);
    a.pointer(hidden);
    Program p = a.program(Profile::r3000a, "relocation");
    const Program named = p;
    p.symbols.clear();
    CHECK(as_assembled(run_analysis(p), named));
    const Result bare = run_analysis(stripped(p));
    CHECK_EQ(bare.analysis.functions.size(), 1u);
    CHECK(bare.problems.empty());
}

// Names without a type, as hand-written code has them, say that something is there and not what: a function outside the others, a label inside one. And an exception handler, which ends with eret.
TEST_CASE(names_without_a_type) {
    Assembler a(0x80010000, true);
    a.function("main");
    a.jr(ra); a.nop();
    a.end_function();
    a.word(0x12345678); a.word(0xFFFFFFF0); a.word(1);                     // data, so that nothing but the name tells
    const uint32_t handler = a.here();
    a.addu(k0, a0, a1); a.sw(k0, 0x100, zero);
    const uint32_t inside = a.here();
    a.lw(k0, 0x100, zero); a.word(0x42000018);
    const uint32_t size = a.here() - handler;
    a.word(1);
    Program p = a.program(Profile::vr4300, "handler");
    const Result without = run_analysis(p);
    CHECK_EQ(without.analysis.functions.size(), 1u);
    p.symbols.push_back({"handler", 0, handler - 0x80010000, 0, SymbolKind::unknown});
    p.symbols.push_back({"handler_reads", 0, inside - 0x80010000, 0, SymbolKind::unknown});
    p.symbols.push_back({"numbers", 0, 8, 12, SymbolKind::data});
    const Result r = run_analysis(p);
    CHECK_EQ(r.analysis.functions.size(), 2u);
    CHECK_EQ(r.size(handler), size);
    const GuestFunction* g = r.function(handler);
    CHECK(g && g->name == "handler");
    CHECK(r.problems.empty());
}

// ---- what is reported
TEST_CASE(problems) {
    {
        Assembler a(0x80010000);                                           // a branch in a delay slot, and a word that is no instruction
        const auto x = a.label(), y = a.label(), bad = a.label(), over = a.label();
        a.beq(a0, zero, x);
        const uint32_t slot = a.here();
        a.b(y); a.nop();
        a.bind(x); a.beq(a1, zero, over); a.nop();
        a.bind(bad); a.word(0xFFFFFFFF); a.word(0xFFFFFFFF);
        a.bind(over); a.bind(y); a.jr(ra); a.nop();
        const Result r = run_analysis(stripped(a.program(Profile::r3000a, "bad")));
        CHECK(r.complains(slot));
        CHECK(r.complains(a.address_of(bad)));
        CHECK_EQ(r.problems.size(), 2u);
        CHECK_EQ(r.analysis.functions.size(), 1u);
        const GuestFunction* g = r.function(0x80010000);
        CHECK(g && g->address + g->size == a.address_of(y) + 8);
        CHECK(g && same_ranges(g->unreached, {{a.address_of(bad), 8}}));                                // the emitter leaves it out
    }
    {
        Assembler a(0x80010000);                                           // out of the end
        a.addiu(v0, zero, 1);
        const uint32_t last = a.here();
        a.addiu(v0, v0, 1);
        const Result r = run_analysis(stripped(a.program(Profile::r5900, "end")));
        CHECK(r.complains(last) && r.problems.size() == 1);
        CHECK_EQ(r.size(0x80010000), 8u);
    }
    {
        Assembler a(0x80010000);                                           // a branch to nowhere; a jump to nowhere is for the table of functions, at run time
        a.word(0x14804000); a.nop();                                       // bne a0, zero, + 0x10000
        a.jal(0x80400000u); a.nop();
        a.jr(ra); a.nop();
        const Result r = run_analysis(stripped(a.program(Profile::allegrex, "out")));
        CHECK(r.complains(0x80010000) && r.problems.size() == 1);
        CHECK_EQ(r.analysis.functions.size(), 1u);
    }
    {
        Assembler a(0x80010000);                                           // a branch as the last word: no slot
        a.addiu(v0, zero, 1);
        a.jr(ra);
        const Result r = run_analysis(stripped(a.program(Profile::iop, "slot")));
        CHECK(r.complains(0x80010004));
    }
    {
        Assembler a(0x80010000);                                           // data that decodes badly, or well, and that nobody reaches
        a.jr(ra); a.nop();
        a.word(0xFFFFFFFF); a.word(0x24020001); a.word(0x12345678); a.word(0x03E00000);
        a.word(13); a.word(0); a.word(1);                                  // break, and what looks like the end of the program after it
        a.word(8); a.word(0); a.word(12); a.word(1);                       // jr zero, syscall
        const Result r = run_analysis(stripped(a.program(Profile::r3000a, "data")));
        CHECK(r.problems.empty());
        CHECK_EQ(r.analysis.functions.size(), 1u);
    }
    {
        Assembler a(0x80010000);
        a.jr(ra); a.nop();
        Program p = stripped(a.program(Profile::r3000a, "entry"));
        p.entry = 0x90000000;
        CHECK(run_analysis(p).complains(0x90000000));
        Config config;
        config.functions.push_back({0x80020000, 0, "elsewhere"});
        CHECK(run_analysis(p, config).complains(0x80020000));
        p.sections[0].code = false;
        CHECK(!run_analysis(p).problems.empty());
    }
}

TEST_CASE(not_code) {
    Assembler a(0x80010000);
    const auto real = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(real); a.nop(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.end_function();
    const uint32_t data = a.here();
    a.addiu(v0, zero, 1); a.jr(ra); a.nop();                               // looks like a function, and the configuration knows better
    a.function("real");
    a.bind(real); a.jr(ra); a.nop();
    const Program p = a.program(Profile::r3000a, "ranges");
    Config config;
    config.not_code.push_back({data, 12});
    CHECK(as_assembled(run_analysis(stripped(p), config), p));
    CHECK_EQ(run_analysis(stripped(p)).analysis.functions.size(), 3u);

    config.not_code[0] = {0x80010008, 4};                                  // in the middle of main: control goes into it
    CHECK(run_analysis(stripped(p), config).complains(0x80010008));
}

// The address of an import is not a function of the program, whether a stub is there or the function that the host replaces.
TEST_CASE(imports) {
    Assembler a(0x80010000);
    const auto stub = a.label(), replaced = a.label(), leaf = a.label();
    a.function("main");
    a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(stub); a.nop(); a.jal(replaced); a.nop(); a.jal(leaf); a.nop(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.function("leaf");
    a.bind(leaf); a.addiu(v0, zero, 1); a.j(replaced); a.nop();
    a.end_function();
    a.bind(replaced); a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jal(leaf); a.nop(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
    a.bind(stub); a.jr(ra); a.nop();
    Program p = a.program(Profile::allegrex, "imports");
    p.imports.push_back({"sceDisplay", "", 0x984C27E7, a.address_of(stub)});
    p.imports.push_back({"", "replaced", 0, a.address_of(replaced)});
    for (const bool named : {true, false}) {
        const Result r = run_analysis(named ? p : stripped(p));
        CHECK(as_assembled(r, p));
        CHECK(!r.function(a.address_of(stub)) && !r.function(a.address_of(replaced)));
        CHECK_EQ(r.size(a.address_of(leaf)), 12u);
    }
}

// Functions that the project names: their size is taken as it is, and one that leaves out the last delay slot gets it back.
TEST_CASE(functions_of_the_configuration) {
    Assembler a(0x80010000);
    const auto after = a.label();
    a.function("main");
    a.jr(ra); a.nop();
    a.end_function();
    a.word(0x12345678); a.word(0xFFFFFFFF);
    const uint32_t odd = a.here();
    a.addu(v0, v1, t5); a.jr(ra); a.nop();                                 // nothing that the search would believe: it reads registers that nobody set
    a.word(0x00000008);                                                    // and what follows is not a function: jr zero without a slot
    a.bind(after);
    const Program p = stripped(a.program(Profile::r3000a, "known"));
    CHECK_EQ(run_analysis(p).analysis.functions.size(), 1u);
    Config config;
    config.functions.push_back({odd, 8, "odd one"});
    const Result r = run_analysis(p, config);
    CHECK_EQ(r.analysis.functions.size(), 2u);
    CHECK_EQ(r.size(odd), 12u);
    const GuestFunction* g = r.function(odd);
    CHECK(g && g->name == "odd one");
    config.functions[0].size = 0;
    CHECK_EQ(run_analysis(p, config).size(odd), 12u);
}

}  // namespace nue::legacy::mips::test
