// The first 64-bit guest: integers, a loop that calls through a pointer, the stack, an address of its own, a system call, the thread's registers.
#include "a64_asm.hpp"
#include "nue_legacy/arm/a64/context.h"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    A64Asm a;
    a.word(0);                                      // the first words of a module are its header
    a.word(0x1000);
    a.label("add");                                 // x0 + x1
    a.add_reg(0, 0, 1);
    a.ret();
    a.label("fold");                                // fold(const uint64_t* list, uint64_t count, uint64_t (*f)(uint64_t, uint64_t))
    a.stp_pre(29, 30, 31, -48);
    a.stp(19, 20, 31, 16);
    a.str(21, 31, 32);
    a.mov(19, 0);
    a.mov(20, 1);
    a.mov(21, 2);
    a.movz(0, 0);
    a.label("loop");
    a.cbz(20, "done");
    a.ldr(1, 19, 0);
    a.add(19, 19, 8);
    a.blr(21);
    a.sub(20, 20, 1);
    a.b("loop");
    a.label("done");
    a.ldr(21, 31, 32);
    a.ldp(19, 20, 31, 16);
    a.ldp_post(29, 30, 31, 48);
    a.ret();
    a.label("sum");                                 // fold with `add`, by an address of this module
    a.adr(2, "add");
    a.b("fold");
    a.label("ask");
    a.svc(0x27);
    a.ret();
    a.label("block");
    a.mrs(0, kTpidrroEl0);
    a.ret();
    a.label("narrow");                              // the low half of 3 - 5, through w registers and memory
    a.movz(1, 3);
    a.subs(1, 1, 5);
    a.str_w(1, 31, 0);
    a.ldr_w(0, 31, 0);
    a.b_cond("carry", 3);                           // lower: there was a borrow
    a.movz(0, 0);
    a.label("carry");
    a.ret();

    Program p;
    p.name = "guest";
    p.isa = Isa::A64;
    p.relocatable = true;
    p.id = {1, 2, 3, 4};
    for (const char* name : {"add", "fold", "sum", "ask", "block", "narrow"}) p.functions.push_back({a.offset(name), 0, name, false});
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.bytes = a.finish();
    s.size = 0x1000;
    p.segments.push_back(std::move(s));
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
