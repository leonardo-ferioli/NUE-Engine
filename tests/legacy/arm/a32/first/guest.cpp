// The first 32-bit guest: ARM and Thumb that call each other, a jump table, a loop, a system call (ARM7TDMI, paged memory), and a second program for the ARM11 (flat
// memory, its thread pointer).
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program rom() {
    A32Asm a(0x08000000);
    // main(uint32_t* out): out[0] = twice the sum of 10 to 1, by a Thumb function; out[1] = the third value of a table; then a system call
    a.label("main");
    a.push(0x4030);                                 // r4, r5, lr
    a.mov(4, reg(0));
    a.ldr_lit(12, "sum_pointer");
    a.mov(14, reg(15));
    a.bx(12);
    a.str(0, 4, 0);
    a.mov(0, imm(2));
    a.bl("choose");
    a.str(0, 4, 4);
    a.svc(0x060000);
    a.pop(0x4030);
    a.bx(14);
    a.label("choose");                              // 0x08000030
    a.cmp(0, imm(3));
    a.word(0x979FF100);                             // ldrls pc, [pc, r0, lsl #2]
    a.b("other");
    for (int i = 0; i < 4; ++i) a.word_of("case" + std::to_string(i));
    for (int i = 0; i < 4; ++i) { a.label("case" + std::to_string(i)); a.mov(0, imm(uint32_t(10 * (i + 1)))); a.bx(14); }
    a.label("other");
    a.dp(MVN, 0, 0, imm(0));
    a.bx(14);
    a.label("sum_pointer");
    a.word_of("sum", 1);
    a.label("sum");
    a.t_push(0x10, true);                           // r4, lr
    a.t_mov(1, 0);
    a.t_mov(2, 10);
    a.label("again");
    a.t_add3(1, 1, 2);
    a.t_sub(2, 1);
    a.t_b("again", NE);
    a.t_lsl(0, 1, 0);
    a.t_bl("twice");
    a.t_pop(0x10, false);
    a.t_pop(0x02, false);
    a.t_bx(1);
    a.label("twice");
    a.t_lsl(0, 0, 1);
    a.t_bx(14);
    Program p;
    p.name = "rom";
    p.isa = Isa::V4T;
    p.entry = a.address("main");
    p.functions.push_back({a.address("sum") + 1, 0, "sum", false});
    Segment s;
    s.name = "rom";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

static Program flat() {
    A32Asm a(0x00100000);
    a.label("add");                                 // r0 + r1
    a.dp(ADD, 0, 0, reg(1));
    a.bx(14);
    a.label("thread_pointer");
    a.mrc(0, 15, 0, 13, 0, 3);
    a.bx(14);
    a.label("apply");                               // r0(r1, r2) + 1, r0 a code pointer; a word through the stack on the way
    a.push(0x4010);
    a.sub(13, 13, imm(8));
    a.str(1, 13, 4);
    a.mov(3, reg(0));
    a.ldr(0, 13, 4);
    a.mov(1, reg(2));
    a.blx_reg(3);
    a.add(0, 0, imm(1));
    a.add(13, 13, imm(8));
    a.pop(0x8010);                                  // r4, pc
    Program p;
    p.name = "flat";
    p.isa = Isa::V6K;
    for (const char* name : {"add", "thread_pointer", "apply"}) p.functions.push_back({a.address(name), 0, name, false});
    Segment s;
    s.name = "text";
    s.address = 0x00100000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    const std::filesystem::path folder = argv[1];
    if (save(rom(), folder / "rom", &error) && save(flat(), folder / "flat", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
