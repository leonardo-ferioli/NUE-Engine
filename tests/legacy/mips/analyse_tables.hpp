// Every way in which compilers write a switch, one function each: the table that is found has to be the one that was written, with as many entries as the comparison allows. After the table comes one more
// address inside the function, which only the comparison tells from an entry. The forms are those of research cpu_mips.md 4.6 and cpu_mips_ext.md 11.3; the expected addresses are the assembler's.
#pragma once

#include "analyse_support.hpp"

#include <functional>

namespace nue::legacy::mips::test {

inline constexpr uint32_t kSwitch = 0x80017F00, kTable = 0x80018010;       // the low half of the table's address is negative
inline constexpr uint32_t kTableHigh = 0x8002;
inline constexpr int32_t kTableLow = -0x7FF0;

struct SwitchShape {
    std::vector<int> order = {0, 1, 2, 1, 3};                              // the case of each entry
    uint32_t global = 0;                                                   // Program::gp
    uint32_t base = 0;                                                     // what the entries count from
    bool bounded = true;
};
// Writes everything up to the jump and its slot, and returns the address of the jump.
using SwitchCode = std::function<uint32_t(Assembler&, Assembler::Label otherwise)>;

inline void check_switch(const char* name, Profile profile, const SwitchCode& code, const SwitchShape& shape = {}) {
    Assembler a(kSwitch, big_endian(profile));
    const auto otherwise = a.label(), done = a.label();
    const Assembler::Label cases[4] = {a.label(), a.label(), a.label(), a.label()};
    a.function("pick");
    const uint32_t jump = code(a, otherwise);
    for (int n = 0; n < 4; ++n) {
        a.bind(cases[n]);
        a.addiu(v0, v0, 16 + n);
        a.j(done);
        a.addiu(v1, zero, n);
    }
    a.bind(otherwise);
    a.addiu(v0, zero, -1);
    a.bind(done);
    a.jr(ra);
    a.nop();
    a.end_function();
    while (a.here() < kTable) a.word(0);
    std::vector<uint32_t> targets;
    for (int n : shape.order) {
        const uint32_t target = a.address_of(cases[n]);
        a.word(target - shape.base);
        if (std::find(targets.begin(), targets.end(), target) == targets.end()) targets.push_back(target);
    }
    a.word(shape.bounded ? a.address_of(done) - shape.base : 0xFFFFFFFF);
    a.word(0xFFFFFFFF);
    Program p = a.program(profile, "switch");
    p.gp = shape.global;

    const int before = nue_test::failures();
    for (const bool named : {true, false}) {
        const Program image = named ? p : stripped(p);
        const Result r = run_analysis(image);
        CHECK(as_assembled(r, p));
        const GuestFunction* g = r.function(kSwitch);
        CHECK(g != nullptr);
        if (!g) continue;
        CHECK(!g->leaves_by_pointer && g->pointer_jumps.empty() && g->unreached.empty());
        CHECK_EQ(g->tables.size(), 1u);
        if (g->tables.size() != 1) continue;
        CHECK_EQ(g->tables[0].jump, jump);
        CHECK_EQ(g->tables[0].table, kTable);
        CHECK(g->tables[0].targets == targets);
        for (uint32_t target : targets) CHECK(g->labels.count(target) == 1);
        CHECK(g->labels.count(a.address_of(otherwise)) == 1 && g->labels.count(a.address_of(done)) == 1);
    }
    if (nue_test::failures() != before) std::printf("  ... in the form \"%s\" for %s\n", name, profile_name(profile));
}

TEST_CASE(switches_of_every_processor) {
    for (const Profile profile : kProfiles) {
        check_switch("scaled in the slot, low half in the load", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("scaled after the slot", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.nop(); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("the slot writes the register that was compared", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.lui(at, kTableHigh);
            a.sll(t0, a0, 2); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("one register for index, address and target", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(t6, a0, 0); a.sltiu(at, t6, 5); a.beq(at, zero, otherwise); a.sll(t6, t6, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t6); a.lw(t6, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t6); a.nop();
            return jump;
        });
        check_switch("base first", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.lui(v1, kTableHigh); a.addiu(v1, v1, kTableLow);
            a.sltiu(v0, a0, 5); a.beq(v0, zero, otherwise); a.sll(v0, a0, 2);
            a.addu(v0, v0, v1); a.lw(v0, 0, v0); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("base first, made with ori, in the slot, added the other way round", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(v0, a0, 5); a.lui(v1, kTable >> 16); a.beq(v0, zero, otherwise); a.ori(v1, v1, kTable & 0xFFFF);
            a.sll(v0, a0, 2); a.addu(v0, v1, v0); a.lw(v0, 0, v0); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("numbers that begin at 5", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(v0, a0, -5); a.sltiu(v1, v0, 5); a.beq(v1, zero, otherwise); a.sll(v0, v0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, v0); a.lw(v0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("numbers that begin at 5, taken from the table's address", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(v0, a0, -5); a.sltiu(v1, v0, 5); a.beq(v1, zero, otherwise); a.sll(v0, a0, 2);
            a.lui(at, (kTable - 20) >> 16); a.addu(at, at, v0); a.lw(v0, int32_t(kTable - 20) & 0xFFFF, at); a.nop();       // 0x80017FFC: another upper half than the table's
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("a branch to the table's code", profile, [](Assembler& a, Assembler::Label otherwise) {
            const auto go = a.label();
            a.sltiu(at, a0, 5); a.bne(at, zero, go); a.sll(t0, a0, 2); a.j(otherwise); a.nop();
            a.bind(go);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("the index kept on the stack", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(sp, sp, -8); a.sw(a0, 4, sp); a.nop();
            a.lw(v0, 4, sp); a.nop(); a.sltiu(v0, v0, 5); a.beq(v0, zero, otherwise); a.nop();
            a.lw(v0, 4, sp); a.nop(); a.sll(v1, v0, 2);
            a.lui(v0, kTableHigh); a.addiu(v0, v0, kTableLow); a.addu(v0, v1, v0); a.lw(v0, 0, v0); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.addiu(sp, sp, 8);
            return jump;
        });
        check_switch("the limit in a register", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(t1, zero, 5); a.sltu(at, a0, t1); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("the largest number in a register", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(t1, zero, 4); a.sltu(at, t1, a0); a.bne(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("a signed comparison after a test for negative numbers", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.bltz(a0, otherwise); a.slti(at, a0, 5); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("a byte, cut out twice", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.andi(v0, a0, 0xFF); a.sltiu(v0, v0, 5); a.beq(v0, zero, otherwise); a.andi(v1, a0, 0xFF);
            a.sll(v1, v1, 2); a.lui(at, kTableHigh); a.addu(at, at, v1); a.lw(v0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("the slot of the jump writes its register", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.move(t0, zero);
            return jump;
        });
        check_switch("the base in a saved register, over a call", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.addiu(sp, sp, -24); a.sw(ra, 20, sp); a.sw(s0, 16, sp); a.lui(s0, kTableHigh); a.addiu(s0, s0, kTableLow);
            a.jalr(a0); a.nop();
            a.sltiu(v1, v0, 5); a.beq(v1, zero, otherwise); a.sll(v0, v0, 2);
            a.addu(v0, v0, s0); a.lw(v0, 0, v0); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });

        SwitchShape by_gp;
        by_gp.global = kTable - 0x40;
        check_switch("the table counted from gp", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.addu(t0, t0, gp); a.lw(t0, 0x40, t0); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        }, by_gp);
        by_gp.base = by_gp.global;
        check_switch("the entries counted from gp", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(at, a0, 5); a.beq(at, zero, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop(); a.addu(t0, t0, gp);
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        }, by_gp);

        SwitchShape masked;
        masked.order = {3, 2, 1, 0, 0, 1, 2, 3};
        check_switch("a mask and no comparison", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.bltz(a1, otherwise); a.andi(v0, a0, 7); a.sll(v0, v0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, v0); a.lw(v0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        }, masked);
        check_switch("a mask that leaves the index scaled", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.bltz(a1, otherwise); a.srl(v0, a0, 6); a.andi(v0, v0, 0x1C);
            a.lui(at, kTableHigh); a.addu(at, at, v0); a.lw(v0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        }, masked);

        SwitchShape open;
        open.bounded = false;
        check_switch("nothing says how long the table is", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.bltz(a1, otherwise); a.sll(t0, a0, 2);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at); a.nop();
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        }, open);
    }
}

TEST_CASE(switches_of_later_processors) {
    for (const Profile profile : {Profile::vr4300, Profile::r5900, Profile::allegrex}) {
        check_switch("a likely branch, whose slot does not run", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sll(t0, a0, 2); a.sltiu(at, a0, 5); a.beql(at, zero, otherwise); a.move(t0, zero);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at);
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
        check_switch("a likely branch to the table's code", profile, [](Assembler& a, Assembler::Label otherwise) {
            const auto go = a.label();
            a.sltiu(at, a0, 5); a.bnel(at, zero, go); a.sll(t0, a0, 2); a.b(otherwise); a.nop();
            a.bind(go);
            a.lui(at, kTableHigh); a.addu(at, at, t0); a.lw(t0, kTableLow, at);
            const uint32_t jump = a.here();
            a.jr(t0); a.nop();
            return jump;
        });
    }
    for (const Profile profile : {Profile::vr4300, Profile::r5900}) {
        check_switch("an index made 64 bits long", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.dsll(v0, a0, 32); a.dsra(v0, v0, 32); a.sltiu(v1, v0, 5); a.beq(v1, zero, otherwise); a.dsll(v0, v0, 2);
            a.lui(v1, kTableHigh); a.daddiu(v1, v1, kTableLow); a.daddu(v0, v0, v1); a.lwu(v0, 0, v0);
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
        check_switch("made longer and scaled with two shifts", profile, [](Assembler& a, Assembler::Label otherwise) {
            a.sltiu(v1, a0, 5); a.beq(v1, zero, otherwise); a.dsll(v0, a0, 32); a.dsra(v0, v0, 30);
            a.lui(v1, kTableHigh); a.addiu(v1, v1, kTableLow); a.addu(v0, v0, v1); a.lw(v0, 0, v0);
            const uint32_t jump = a.here();
            a.jr(v0); a.nop();
            return jump;
        });
    }
}

// Two tables without a bound, one after the other: the second one ends the first.
TEST_CASE(neighbouring_tables) {
    Assembler a(0x80010000);
    const auto first = a.label(), second = a.label(), other = a.label(), out = a.label();
    const Assembler::Label c[4] = {a.label(), a.label(), a.label(), a.label()};
    const auto jump_through = [&](Assembler::Label table) {
        a.sll(t0, a0, 2); a.lui_high(at, table); a.addu(at, at, t0); a.lw_low(t0, table, at); a.nop();
        const uint32_t jump = a.here();
        a.jr(t0); a.nop();
        return jump;
    };
    a.function("two");
    a.bltz(a1, other); a.nop();
    const uint32_t jump_a = jump_through(first);
    a.bind(c[0]); a.b(out); a.addiu(v0, zero, 1);
    a.bind(c[1]); a.b(out); a.addiu(v0, zero, 2);
    a.bind(other);
    const uint32_t jump_b = jump_through(second);
    a.bind(c[2]); a.b(out); a.addiu(v0, zero, 3);
    a.bind(c[3]); a.addiu(v0, zero, 4);
    a.bind(out); a.jr(ra); a.nop();
    a.end_function();
    a.bind(first); a.pointer(c[0]); a.pointer(c[1]);
    a.bind(second); a.pointer(c[2]); a.pointer(c[3]); a.pointer(c[2]);
    a.word(0xFFFFFFFF);
    const Program p = a.program(Profile::r3000a, "two");
    const Result r = run_analysis(stripped(p));
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(0x80010000);
    CHECK(g && g->tables.size() == 2);
    if (!g || g->tables.size() != 2) return;
    for (const JumpTable& t : g->tables) {
        CHECK(t.jump == jump_a || t.jump == jump_b);
        const std::vector<uint32_t> expected = t.jump == jump_a ? std::vector<uint32_t>{a.address_of(c[0]), a.address_of(c[1])} : std::vector<uint32_t>{a.address_of(c[2]), a.address_of(c[3])};
        CHECK(t.targets == expected);
    }
}

// In a relocatable program each entry has a relocation, and the word after the last one, though it is an address of the function, has none.
TEST_CASE(table_with_relocations) {
    Assembler a(0x00000000);
    const auto table = a.label(), other = a.label(), out = a.label();
    const Assembler::Label c[2] = {a.label(), a.label()};
    a.function("pick");
    a.bltz(a1, other); a.sll(t0, a0, 2);
    a.lui_high(at, table); a.addu(at, at, t0); a.lw_low(t0, table, at); a.jr(t0); a.nop();
    a.bind(c[0]); a.b(out); a.addiu(v0, zero, 1);
    a.bind(c[1]); a.b(out); a.addiu(v0, zero, 2);
    a.bind(other); a.addiu(v0, zero, 3);
    a.bind(out); a.jr(ra); a.nop();
    a.end_function();
    a.bind(table); a.pointer(c[0]); a.pointer(c[1]); a.pointer(c[0]);
    a.word(a.address_of(out));
    a.word(0xFFFFFFFF);
    Program p = a.program(Profile::allegrex, "relocatable");
    p.sections[0].relocatable = true;
    const Result r = run_analysis(p);
    CHECK(as_assembled(r, p));
    const GuestFunction* g = r.function(0);
    CHECK(g && g->tables.size() == 1);
    if (g && g->tables.size() == 1) CHECK((g->tables[0].targets == std::vector<uint32_t>{a.address_of(c[0]), a.address_of(c[1])}));
}

// The same instructions read an array of functions: no switch, and each of them is a function.
TEST_CASE(array_of_functions) {
    for (const bool checked : {true, false}) {
        Assembler a(0x80010000);
        const auto table = a.label(), other = a.label(), f1 = a.label(), f2 = a.label();
        a.function("dispatch");
        if (checked) { a.sltiu(at, a0, 2); a.beq(at, zero, other); } else { a.bltz(a0, other); }
        a.sll(t0, a0, 2);
        a.lui_high(at, table); a.addu(at, at, t0); a.lw_low(t9, table, at); a.nop();
        const uint32_t jump = a.here();
        a.jr(t9); a.nop();
        a.bind(other); a.jr(ra); a.move(v0, zero);
        for (const auto& f : {f1, f2}) {
            a.function(f.id == f1.id ? "one" : "two");
            a.bind(f);
            a.addiu(sp, sp, -24); a.sw(ra, 16, sp); a.jalr(a1); a.nop(); a.lw(ra, 16, sp); a.nop(); a.jr(ra); a.addiu(sp, sp, 24);
        }
        a.end_function();
        a.bind(table); a.pointer(f1); a.pointer(f2); a.word(0xFFFFFFFF);
        const Program p = a.program(Profile::iop, "array");
        const Result r = run_analysis(stripped(p));
        CHECK(as_assembled(r, p));
        const GuestFunction* g = r.function(0x80010000);
        CHECK(g && g->tables.empty() && g->leaves_by_pointer && g->pointer_jumps == std::set<uint32_t>{jump});
    }
}

// What the configuration says goes before what is found.
TEST_CASE(table_of_the_configuration) {
    Everything e = everything(Profile::vr4300);
    Config config;
    config.jump_tables[e.jump] = {e.targets[2], e.targets[0]};
    Result r = run_analysis(stripped(e.program), config);
    const GuestFunction* g = nullptr;
    for (const GuestFunction& f : r.analysis.functions) if (e.jump - f.address < f.size) g = &f;
    CHECK(g && g->tables.size() == 1);
    if (g && g->tables.size() == 1) {
        CHECK_EQ(g->tables[0].table, 0u);
        CHECK(g->tables[0].targets == config.jump_tables[e.jump]);
        CHECK(!g->unreached.empty() && g->unreached[0].address == e.targets[1]);                      // the case that is not in it any more
    }
    CHECK(r.problems.empty());
    config.jump_tables[e.jump] = {e.targets[0], 0x80010000};                                           // main is another function
    r = run_analysis(stripped(e.program), config);
    CHECK(r.complains(e.jump));
}

}  // namespace nue::legacy::mips::test
