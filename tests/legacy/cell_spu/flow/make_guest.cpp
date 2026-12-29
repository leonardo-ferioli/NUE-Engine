// A program of many small cases, one for each way in which control can go. It begins with a switch over $3, the number of the case (cases.hpp). $10 is where most of them compute.
#include "flow/cases.hpp"
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
// A frame as the ABI has it.
void enter(Assembler& a) { a.i(Op::stqd, 0, 16, 1), a.i(Op::stqd, 1, -32, 1), a.i(Op::ai, 1, 1, -32); }
void leave(Assembler& a) { a.i(Op::ai, 1, 1, 32), a.i(Op::lqd, 0, 16, 1), a.back(); }
void end(Assembler& a) { a.stop(int32_t(kEnd)); }

// Calls with the link in $0 and in $4, one inside of the other.
void links(Assembler& a) {
    const Label outer = a.label(), inner = a.label();
    a.i(Op::il, 10, 5);
    a.call(outer);
    a.i(Op::ai, 10, 10, 1);
    a.to(Op::brsl, 4, inner);
    a.i(Op::ai, 10, 10, 2);
    a.call(outer);
    end(a);
    a.bind(outer);
    enter(a);
    a.i(Op::shli, 10, 10, 1);
    a.to(Op::brsl, 4, inner);
    a.i(Op::ai, 10, 10, 3);
    leave(a);
    a.bind(inner);
    a.i(Op::mpyi, 10, 10, 7);
    a.i(Op::bi, 4);
}

// bisl with an address that the code makes, with one from a table that lies between the functions, and with the link in the register that holds the address.
void indirect(Assembler& a) {
    const Label f = a.label(), g = a.label(), h = a.label(), table = a.label(), loop = a.label();
    a.i(Op::il, 10, 1);
    a.to(Op::ila, 5, f);
    a.i(Op::bisl, 0, 5);
    a.i(Op::il, 11, 0);
    a.to(Op::ila, 82, table);                                       // a register that a function gives back as it was
    a.bind(loop);
    a.i(Op::shli, 13, 11, 2);
    a.i(Op::lqx, 14, 82, 13);
    a.i(Op::a, 15, 82, 13);
    a.i(Op::rotqby, 14, 14, 15);
    a.i(Op::bisl, 14, 14);
    a.i(Op::ai, 11, 11, 1);
    a.i(Op::ceqi, 15, 11, 3);
    a.to(Op::brz, 15, loop);
    end(a);
    a.align(16);
    a.bind(table);
    a.word_of(g), a.word_of(h), a.word_of(g), a.word(0);
    a.bind(f);
    a.i(Op::ai, 10, 10, 40);
    a.back();
    a.bind(g);
    a.i(Op::mpyi, 10, 10, 3);
    a.i(Op::bi, 14);
    a.bind(h);
    a.i(Op::ai, 10, 10, 488);
    a.i(Op::bi, 14);
}

// A switch as compilers write it, over all of its cases and one that it does not have. The table lies right behind the branch.
void absolute_table(Assembler& a) {
    const Label loop = a.label(), table = a.label(), done = a.label(), other = a.label(), cases[5] = {a.label(), a.label(), a.label(), a.label(), a.label()};
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 0);
    a.bind(loop);
    a.i(Op::clgti, 12, 11, 4);
    a.to(Op::brnz, 12, other);
    a.to(Op::ila, 13, table);
    a.i(Op::shli, 14, 11, 2);
    a.i(Op::a, 15, 13, 14);
    a.i(Op::lqx, 16, 13, 14);
    a.i(Op::rotqby, 16, 16, 15);
    a.i(Op::bi, 16);
    a.bind(table);
    for (const Label c : cases) a.word_of(c);
    for (int n = 0; n < 5; ++n) {
        a.bind(cases[n]);
        a.i(Op::shli, 10, 10, 3);
        a.i(Op::ai, 10, 10, n + 1);
        if (n != 3) a.to(Op::br, done);                             // the fourth one runs on into the fifth
    }
    a.bind(done);
    a.i(Op::ai, 11, 11, 1);
    a.to(Op::br, loop);
    a.bind(other);
    end(a);
}

// The same with distances from the table, as code that can lie anywhere has it.
void relative_table(Assembler& a) {
    const Label loop = a.label(), here = a.label(), done = a.label();
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 0);
    a.bind(loop);
    a.to(Op::brsl, 13, here);
    a.bind(here);
    constexpr int32_t kCode = 7 * 4, kTable = 4 * 4, kCase = 3 * 4;  // bytes: from `here` to the table, of the table, of each case
    a.i(Op::ai, 13, 13, kCode);
    a.i(Op::shli, 14, 11, 2);
    a.i(Op::a, 15, 13, 14);
    a.i(Op::lqx, 16, 13, 14);
    a.i(Op::rotqby, 16, 16, 15);
    a.i(Op::a, 16, 16, 13);
    a.i(Op::bi, 16);
    for (int32_t n = 0; n < 4; ++n) a.word(uint32_t(kTable + n * kCase));
    for (int32_t n = 0; n < 4; ++n) {
        a.i(Op::shli, 10, 10, 3);
        a.i(Op::ai, 10, 10, n + 1);
        a.to(Op::br, done);
    }
    a.bind(done);
    a.i(Op::ai, 11, 11, 1);
    a.i(Op::ceqi, 12, 11, 4);
    a.to(Op::brz, 12, loop);
    end(a);
}

// Functions that end in a branch to another one, to its beginning and into its middle.
void tails(Assembler& a) {
    const Label f = a.label(), g = a.label(), middle = a.label(), loop = a.label();
    a.i(Op::il, 10, 3), a.i(Op::il, 11, 3);
    a.bind(loop);
    a.call(f);
    a.call(g);
    a.i(Op::ai, 11, 11, -1);
    a.to(Op::brnz, 11, loop);
    end(a);
    a.bind(f);
    a.i(Op::ai, 10, 10, 11);
    a.i(Op::andi, 12, 10, 1);
    a.to(Op::brz, 12, middle);
    a.i(Op::mpyi, 10, 10, 5);
    a.to(Op::br, g);
    a.bind(g);
    a.i(Op::ai, 10, 10, 1);
    a.bind(middle);
    a.i(Op::mpyi, 10, 10, 3);
    a.back();
}

// fib(12), with everything that has to survive a call on the stack.
void recursion(Assembler& a) {
    const Label fib = a.label(), small = a.label();
    a.i(Op::il, 10, 12);
    a.call(fib);
    end(a);
    a.bind(fib);
    a.i(Op::clgti, 11, 10, 1);
    a.to(Op::brz, 11, small);
    a.i(Op::stqd, 0, 16, 1), a.i(Op::stqd, 80, -16, 1), a.i(Op::stqd, 81, -32, 1), a.i(Op::stqd, 1, -64, 1), a.i(Op::ai, 1, 1, -64);
    a.move(80, 10);
    a.i(Op::ai, 10, 80, -1);
    a.call(fib);
    a.move(81, 10);
    a.i(Op::ai, 10, 80, -2);
    a.call(fib);
    a.i(Op::a, 10, 10, 81);
    a.i(Op::ai, 1, 1, 64), a.i(Op::lqd, 0, 16, 1), a.i(Op::lqd, 80, -16, 1), a.i(Op::lqd, 81, -32, 1);
    a.back();
    a.bind(small);
    a.back();
}

// Branches to a register that holds a number: one place, and one that the code chooses by its bits.
void constant_target(Assembler& a) {
    const Label over = a.label(), left = a.label(), right = a.label(), join = a.label();
    a.i(Op::il, 10, 1), a.i(Op::il, 11, 6);
    a.to(Op::ila, 5, over);
    a.i(Op::bi, 5);
    a.i(Op::il, 10, 100);
    a.bind(over);
    a.i(Op::shli, 10, 10, 1);
    a.i(Op::andi, 12, 10, 4);
    a.i(Op::ceqi, 12, 12, 0);
    a.to(Op::ila, 6, left), a.to(Op::ila, 7, right);
    a.i(Op::selb, 6, 6, 7, 12);
    a.i(Op::bi, 6);
    a.bind(left);
    a.i(Op::ai, 10, 10, 1);
    a.to(Op::br, join);
    a.bind(right);
    a.i(Op::ai, 10, 10, 2);
    a.bind(join);
    a.i(Op::ai, 11, 11, -1);
    a.to(Op::brnz, 11, over);
    end(a);
}

// The branches with a condition, by number and through a register: with words and halfwords that are 0 and that are not.
void conditional(Assembler& a) {
    const Label loop = a.label(), test = a.label(), out = a.label(), numbers = a.label();
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 0);
    a.to(Op::ila, 9, numbers);
    a.bind(loop);
    a.i(Op::shli, 12, 11, 2);
    a.i(Op::lqx, 13, 9, 12);
    a.i(Op::a, 14, 9, 12);
    a.i(Op::rotqby, 13, 13, 14);
    a.call(test);
    a.i(Op::a, 10, 10, 20);
    a.i(Op::roti, 10, 10, 5);
    a.i(Op::ai, 11, 11, 1);
    a.i(Op::ceqi, 12, 11, 4);
    a.to(Op::brz, 12, loop);
    end(a);
    a.align(16);
    a.bind(numbers);
    a.quad(0, 0x00010000, 0x00000001, 0x00010001);
    a.bind(test);
    a.i(Op::il, 20, 1);
    a.i(Op::biz, 13, 0);
    a.i(Op::il, 20, 2);
    a.i(Op::bihz, 13, 0);
    a.to(Op::ila, 5, out);
    for (const Op op : {Op::brz, Op::brnz, Op::brhz, Op::brhnz}) {
        const Label over = a.label();
        a.to(op, 13, over);
        a.i(Op::ai, 20, 20, 7);
        a.bind(over);
        a.i(Op::shli, 20, 20, 1);
    }
    a.i(Op::rotmi, 21, 13, -16);
    a.i(Op::bihnz, 21, 5);
    a.i(Op::ai, 20, 20, 9);
    a.i(Op::binz, 13, 0);
    a.i(Op::ai, 20, 20, 1);                                         // never
    a.bind(out);
    a.i(Op::ai, 20, 20, 3);
    a.back();
}

// bra and brasl.
void absolute(Assembler& a) {
    const Label f = a.label(), over = a.label();
    a.i(Op::il, 10, 9);
    a.to(Op::brasl, 0, f);
    a.to(Op::bra, over);
    a.i(Op::il, 10, 0);
    a.bind(over);
    a.i(Op::ai, 10, 10, 1);
    end(a);
    a.bind(f);
    a.i(Op::shli, 10, 10, 4);
    a.back();
}

// Stops in a function inside of a function: some that the host answers at once, some that leave run(), which then begins again with none of the calls on the host's stack.
void nested_stop(Assembler& a) {
    const Label f = a.label(), g = a.label(), loop = a.label();
    a.i(Op::il, 10, 1), a.i(Op::il, 80, 3);
    a.bind(loop);
    a.call(f);
    a.i(Op::ai, 80, 80, -1);
    a.to(Op::brnz, 80, loop);
    end(a);
    a.bind(f);
    enter(a);
    a.i(Op::shli, 10, 10, 1);
    a.call(g);
    a.i(Op::ai, 10, 10, 5);
    a.stop(0x91);
    a.call(g);
    leave(a);
    a.bind(g);
    a.i(Op::ai, 10, 10, 1);
    a.stop(0x10);
    a.i(Op::mpyi, 10, 10, 3);
    a.stop(0x90);
    a.i(Op::ai, 10, 10, 1);
    a.i(Op::stopd);
    a.i(Op::ai, 10, 10, 2);
    a.back();
}

// Channels in a function that keeps several numbers over them.
void channels(Assembler& a) {
    const Label f = a.label(), loop = a.label();
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 4);
    a.bind(loop);
    a.call(f);
    a.i(Op::ai, 11, 11, -1);
    a.to(Op::brnz, 11, loop);
    a.i(Op::wrch, WrSRR0, 10);
    a.i(Op::rdch, 13, RdSRR0);
    a.i(Op::rdch, 14, RdMachStat);
    a.i(Op::rchcnt, 15, RdSRR0);
    end(a);
    a.bind(f);
    a.i(Op::rdch, 20, RdInMbox);
    a.i(Op::a, 21, 20, 10);
    a.i(Op::rdch, 22, RdDec);
    a.i(Op::rchcnt, 23, WrOutMbox);
    a.i(Op::a, 24, 21, 22);
    a.i(Op::a, 24, 24, 23);
    a.i(Op::wrch, WrOutMbox, 24);
    a.i(Op::a, 10, 24, 21);
    a.i(Op::rdch, 24, RdSigNotify1);
    a.i(Op::wrch, WrDec, 22);
    a.i(Op::sf, 10, 24, 10);
    a.back();
}

// Events as interrupts: taken after a channel, at the branch that allows them, and at a call that does. The handler is at 0; a write to channel 21 makes an event wait.
void interrupts(Assembler& a) {
    const Label on = a.label(), off = a.label(), again = a.label(), last = a.label(), f = a.label(), loop = a.label();
    a.i(Op::il, 71, 0), a.i(Op::il, 72, 0), a.i(Op::il, 75, 0);
    a.to(Op::ila, 2, on);
    a.enabling(Op::bi, 2);
    a.bind(on);
    a.i(Op::wrch, MfcCmd, 71);
    a.i(Op::ai, 72, 72, 10);
    a.i(Op::wrch, MfcCmd, 72);
    a.i(Op::rdch, 73, RdMachStat);
    a.bind(loop);
    a.i(Op::ai, 72, 72, 1);
    a.i(Op::clgti, 74, 72, 40);
    a.to(Op::brz, 74, loop);
    a.to(Op::ila, 2, off);
    a.disabling(Op::bi, 2);
    a.bind(off);
    a.i(Op::rdch, 74, RdMachStat);
    a.i(Op::wrch, MfcCmd, 74);
    a.i(Op::rdch, 76, RdDec);
    a.to(Op::ila, 2, again);
    a.enabling(Op::bi, 2);
    a.bind(again);
    a.to(Op::ila, 2, last);
    a.disabling(Op::bi, 2);
    a.bind(last);
    a.i(Op::wrch, MfcCmd, 76);
    a.to(Op::ila, 5, f);
    a.enabling(Op::bisl, 0, 5);
    a.i(Op::ai, 75, 75, 100);
    end(a);
    a.bind(f);
    a.i(Op::ai, 75, 75, 1);
    a.i(Op::wrch, MfcCmd, 75);
    a.i(Op::ai, 75, 75, 1);
    a.disabling(Op::bi, 0);
}
void handler(Assembler& a) {
    a.i(Op::rdch, 70, RdSRR0);
    a.i(Op::ai, 71, 71, 1);
    a.i(Op::wrch, WrEventAck, 71);
    a.enabling(Op::iret);
}

// bisled: a call only when an event waits. The link is set in any case.
void event_call(Assembler& a) {
    const Label f = a.label();
    a.i(Op::il, 10, 1), a.i(Op::il, 11, 2);
    a.to(Op::ila, 5, f);
    a.i(Op::bisled, 0, 5);
    a.i(Op::a, 10, 10, 0);
    a.i(Op::wrch, MfcCmd, 10);
    a.i(Op::bisled, 0, 5);
    a.i(Op::a, 10, 10, 11);
    a.i(Op::bisled, 4, 5);
    end(a);
    a.bind(f);
    a.i(Op::ai, 11, 11, 30);
    a.i(Op::wrch, WrEventAck, 11);
    a.back();
}

// sync leaves the code, and comes back to it when nothing has changed.
void syncs(Assembler& a) {
    const Label loop = a.label();
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 3);
    a.bind(loop);
    a.i(Op::ai, 10, 10, 3);
    a.i(Op::sync);
    a.i(Op::shli, 10, 10, 1);
    a.i(Op::dsync);
    a.i(Op::ai, 11, 11, -1);
    a.to(Op::brnz, 11, loop);
    end(a);
}

// Calls that never come back: nothing to an SPU, whose calls only write a register.
void deep(Assembler& a) {
    const Label f = a.label(), out = a.label();
    a.load(10, 200000);
    a.i(Op::il, 11, 0);
    a.bind(f);
    a.i(Op::ai, 10, 10, -1);
    a.i(Op::ai, 11, 11, 3);
    a.to(Op::brz, 10, out);
    a.call(f);
    a.i(Op::ai, 11, 11, 1);
    a.back();
    a.bind(out);
    end(a);
}
// Two functions that call each other so, one of them through a register that somebody else has filled.
void deep_pair(Assembler& a) {
    const Label f = a.label(), g = a.label(), out = a.label();
    a.load(10, 100000);
    a.i(Op::il, 11, 0);
    a.to(Op::ila, 5, f);
    a.call(f);
    end(a);
    a.bind(f);
    a.i(Op::ai, 11, 11, 1);
    a.call(g);
    a.i(Op::ai, 11, 11, 1);
    a.back();
    a.bind(g);
    a.i(Op::ai, 10, 10, -1);
    a.to(Op::brz, 10, out);
    a.i(Op::bisl, 0, 5);
    a.back();
    a.bind(out);
    end(a);
}

// Asserts that hold not, and one that does. $10 counts what was passed.
void halts(Assembler& a) {
    a.i(Op::il, 10, 0), a.i(Op::il, 11, -5), a.i(Op::il, 12, 7);
    a.i(Op::heq, 11, 12), a.i(Op::ai, 10, 10, 1);
    a.i(Op::hgt, 11, 12), a.i(Op::ai, 10, 10, 1);
    a.i(Op::hlgt, 12, 11), a.i(Op::ai, 10, 10, 1);
    a.i(Op::heqi, 11, 5), a.i(Op::ai, 10, 10, 1);
    a.i(Op::hgti, 11, -5), a.i(Op::ai, 10, 10, 1);
    a.i(Op::hlgti, 12, 7), a.i(Op::ai, 10, 10, 1);
    a.i(Op::hlgti, 11, 7), a.i(Op::ai, 10, 10, 1);
    end(a);
}

// ---- what another thread ends
void poll(Assembler& a) {                                           // a word that somebody else writes
    const Label loop = a.label();
    a.i(Op::il, 10, 1);
    a.i(Op::wrch, WrOutMbox, 10);
    a.bind(loop);
    a.i(Op::lqa, 4, int32_t(kFlag));
    a.to(Op::brz, 4, loop);
    end(a);
}
void endless(Assembler& a) {                                        // nothing in the loop asks anybody
    const Label loop = a.label();
    a.i(Op::il, 10, 1);
    a.i(Op::wrch, WrOutMbox, 10);
    a.bind(loop);
    a.i(Op::ai, 10, 10, 1);
    a.to(Op::br, loop);
}
void stands_still(Assembler& a) {
    a.i(Op::il, 10, 1);
    a.i(Op::wrch, WrOutMbox, 10);
    a.i(Op::br, 0);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0);
    handler(a);
    a.skip_to(kEntry);
    const Label table = a.label();
    a.i(Op::shli, 4, 3, 2);
    a.to(Op::ila, 5, table);
    a.i(Op::a, 6, 5, 4);
    a.i(Op::lqx, 7, 5, 4);
    a.i(Op::rotqby, 7, 7, 6);
    a.i(Op::bi, 7);
    a.align(16);
    a.bind(table);
    using Write = void (*)(Assembler&);
    static constexpr Write kWrite[kAll] = {links, indirect, absolute_table, relative_table, tails, recursion, constant_target, conditional, absolute, nested_stop, channels, interrupts, event_call, syncs, deep,
                                           deep_pair, halts, poll, endless, stands_still};
    std::vector<Label> begins;
    for (uint32_t n = 0; n < kAll; ++n) begins.push_back(a.label()), a.word_of(begins[n]);
    for (uint32_t n = 0; n < kAll; ++n) a.bind(begins[n]), kWrite[n](a);
    const std::vector<uint8_t> file = a.elf(kEntry, "flow");
    std::ofstream out(std::string(argv[1]) + "/guest.elf", std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return out.good() ? 0 : 1;
}
