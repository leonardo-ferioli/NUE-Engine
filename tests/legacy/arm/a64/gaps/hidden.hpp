// A module of which the recompiler is told one function, `start`. Everything else is found: through calls, through pointers in data, through an address that code makes, or
// because it stands between two others. Made twice: by guest.cpp for the recompiler, by run.cpp to know where the functions are.
#pragma once
#include "a64/switches/builder.hpp"

namespace a64_test {

struct Hidden : Guest {
    Hidden() {
        label("start");                                                     // start(which, x): methods[which](x) + 1
        stp_pre(29, 30, 31, -16);
        place_of(9, "methods");
        ldr_index(8, 9, 0);
        mov(0, 1);
        blr(8);
        bl("plus one");
        ldp_post(29, 30, 31, 16);
        ret();
        label("plus one");
        add(0, 0, 1);
        ret();
        for (const uint32_t v : {0x6C6C6568u, 0x77202C6Fu, 0x646C726Fu, 0x0000000Au}) word(v);

        label("adds");                                                      // only the table names these
        add(0, 0, 10);
        ret();
        label("doubles");
        stp_pre(29, 30, 31, -16);
        bl("twice");
        ldp_post(29, 30, 31, 16);
        ret();
        label("twice");                                                     // only a method that only the table names calls it
        add_reg(0, 0, 0);
        ret();
        label("counts");                                                    // jumps into the middle of another function
        mov(1, 0);
        movz(0, 0);
        b("sum loop");
        label("sum");                                                       // 1 + 2 + ... + x, from 100
        mov(1, 0);
        movz(0, 100);
        label("sum loop");
        cbz(1, "sum done");
        add_reg(0, 0, 1);
        sub(1, 1, 1);
        b("sum loop");
        label("sum done");
        ret();
        pointers("methods", {"adds", "doubles", "counts", "sum", "calls back", "tries", "checks", "reads a word", "goes on", "in the middle"});

        label("calls back");                                                // gives another the address of a function
        stp_pre(29, 30, 31, -16);
        adrp(1, "callback");
        add_page(1, 1, "callback");
        bl("apply");
        ldp_post(29, 30, 31, 16);
        ret();
        label("apply");
        br(1);
        label("callback");
        add_lsl(0, 0, 0, 2);
        ret();

        label("tries");                                                     // tries(x): r = save(); if (!r) dives(x); return r + 1000
        sub(31, 31, 256);
        stp(29, 30, 31, 0);
        str(19, 31, 16);
        mov(19, 0);
        add(0, 31, 128);
        bl("save");
        cbnz(0, "tried");
        add(0, 31, 128);
        mov(1, 19);
        bl("dives");
        movz(0, 7);
        label("tried");
        add(0, 0, 1000);
        ldr(19, 31, 16);
        ldp(29, 30, 31, 0);
        add(31, 31, 256);
        ret();
        label("dives");                                                     // dives(buffer, x): x deep, then back to where save() was called, with x at the start + 1
        stp_pre(29, 30, 31, -32);
        stp(19, 20, 31, 16);
        mov(19, 0);
        add(20, 1, 1);
        cbz(1, "deep enough");
        sub(1, 1, 1);
        bl("dives");
        label("deep enough");
        mov(0, 19);
        mov(1, 20);
        bl("leave");
        word(0xFFFFFFFF);                                                   // nobody comes back
        label("save");
        for (uint32_t r = 19; r < 29; r += 2) stp(r, r + 1, 0, int32_t(r - 19) * 8);
        stp(29, 30, 0, 80);
        add(2, 31, 0);
        str(2, 0, 104);
        movz(0, 0);
        ret();
        label("leave");
        for (uint32_t r = 19; r < 29; r += 2) ldp(r, r + 1, 0, int32_t(r - 19) * 8);
        ldp(29, 30, 0, 80);
        ldr(2, 0, 104);
        add(31, 2, 0);
        mov(0, 1);
        ret();

        label("checks");
        cbz(0, "bad");
        ret();
        label("bad");
        bl("fails");
        word(0x94000001);                                                   // looks like a call
        word(0xFFFFFFFF);
        label("fails");
        movz(0, 99);
        brk();

        label("reads a word");
        mov(19, 30);
        bl("number");
        word(1234);
        add(0, 0, 1);
        ret(19);
        label("number");                                                    // the word behind the call
        ldr_w(0, 30);
        add(30, 30, 4);
        ret();

        label("goes on");                                                   // into the function behind it, which is one too
        add(0, 0, 5);
        label("in the middle");
        add(0, 0, 3);
        ret();
        align(16);
        label("nobody");                                                    // nothing at all names it
        stp_pre(29, 30, 31, -16);
        bl("twice");
        ldp_post(29, 30, 31, 16);
        b("plus one");
        nop();
        word(0);
    }
    Program made() { return program({{"start", ""}}, "guest"); }
};

}  // namespace a64_test
