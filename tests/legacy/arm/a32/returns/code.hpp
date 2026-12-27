// Functions that do not come back the way they were called, as people write them in assembly: setjmp and longjmp, a switch between two stacks, a callee that throws away its
// caller's frame, functions with two entries, and calls that nobody comes back from. The same program is analysed (test_a32_analysis_returns.cpp) and run (run.cpp).
#pragma once
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <utility>

namespace returns_test {
using namespace arm_test;
using nue::legacy::arm::Isa;

struct Returns {
    nue::legacy::arm::Program program;
    std::map<std::string, uint32_t> at;                                 // keys by name
};

inline Returns returns(Isa isa) {
    A32Asm a(0x08000000);
    Returns r;
    std::vector<std::pair<std::string, uint32_t>> named;                // label, state
    const auto arm = [&](const std::string& name) { a.pool(); a.align(4); a.label(name); named.push_back({name, 0}); };
    const auto thumb = [&](const std::string& name) { a.pool(); a.align(4); a.label(name); named.push_back({name, 1}); };

    // ---- setjmp and longjmp. The buffer has r4 to r11, sp and lr
    arm("save");                                                        // int save(uint32_t* buffer): 0 now, and what `jump` says when it comes back again
    a.stm(0, 0x6FF0);
    a.mov(0, imm(0));
    a.bx(14);
    arm("jump");                                                        // void jump(uint32_t* buffer, int value)
    a.mov(2, reg(0));
    a.mov(0, reg(1));
    a.ldm(2, 0x6FF0);
    a.bx(14);
    arm("tries");                                                       // 100 + what came back; the depth from which it is thrown is r1
    a.push(0x4030);
    a.mov(4, reg(0));                                                   // the buffer
    a.mov(5, reg(1));
    a.bl("save");
    a.label("saved");                                                   // where the guest comes back to twice
    a.cmp(0, imm(0));
    a.b("thrown", NE);
    a.mov(0, reg(4));
    a.mov(1, reg(5));
    a.bl("deep");
    a.mov(0, imm(1));                                                   // never
    a.pop(0x4030);
    a.bx(14);
    a.label("thrown");
    a.add(0, 0, imm(100));
    a.pop(0x4030);
    a.bx(14);
    arm("deep");                                                        // calls itself r1 times, then jumps with 7
    a.push(0x4010);
    a.cmp(1, imm(0));
    a.b("throws", EQ);
    a.sub(1, 1, imm(1));
    a.bl("deep");
    a.pop(0x4010);
    a.bx(14);
    a.label("throws");
    a.mov(1, imm(7));
    a.bl("jump");
    a.word(0xFFFFFFFF);                                                 // jump does not come back: its shape says so, and no instruction follows
    thumb("t_tries");                                                   // the same from Thumb, through a veneer
    a.t_push(0x30, true);
    a.t_add3i(4, 0, 0);
    a.t_add3i(5, 1, 0);
    a.t_bl("t_save");
    a.label("t_saved");
    a.t_cmp(0, 0);
    a.t_b("t_thrown", NE);
    a.t_add3i(0, 4, 0);
    a.t_add3i(1, 5, 0);
    a.t_bl("t_deep");
    a.label("t_thrown");
    a.t_add(0, 200);
    a.t_pop(0x30, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    thumb("t_save");
    a.t_bx(15);
    a.half(0x46C0);
    a.b("save");
    thumb("t_deep");
    a.t_bx(15);
    a.half(0x46C0);
    a.b("deep");

    // ---- a frame that the callee takes away
    arm("outer");                                                       // inner's answer + 1000 when it comes back here, without it when inner leaves for outer's caller
    a.push(0x4010);
    a.bl("inner");
    a.add(0, 0, imm(1000));
    a.pop(0x4010);
    a.bx(14);
    arm("inner");                                                       // r0 + 1; from 10 on it returns to the caller of outer
    a.add(0, 0, imm(1));
    a.cmp(0, imm(10));
    a.bx(14, LT);
    a.ldm(13, 0x4010, Block::IA, true);
    a.bx(14);

    // ---- two entries
    arm("add_three");                                                   // falls into the next one
    a.add(0, 0, imm(1));
    arm("add_two");
    a.add(0, 0, imm(2));
    a.bx(14);
    arm("with_ten");                                                    // jumps into the middle of a loop that is too long to have twice: sum = 10, then the loop from there
    a.mov(1, imm(10));
    a.b("loop_middle");
    arm("long_loop");                                                   // sum = 0; r0 times: sum += 1 (70 times), then sum += 100
    a.mov(1, imm(0));
    a.label("loop");
    for (int n = 0; n < 70; ++n) a.add(1, 1, imm(1));
    a.label("loop_middle");
    a.add(1, 1, imm(100));
    for (int n = 0; n < 70; ++n) a.nop();
    a.subs(0, 0, imm(1));
    a.b("loop", NE);
    a.mov(0, reg(1));
    a.bx(14);

    // ---- a second stack: `there` runs on it, and each `turn` changes sides
    arm("turn");                                                        // void turn(uint32_t* mine, uint32_t* other): both have r4 to r11, sp, lr
    a.stm(0, 0x6FF0);
    a.ldm(1, 0xAFF0);
    arm("here");                                                        // r0: room for two buffers and a stack behind them. Gives 3 turns' worth
    a.push(0x4070);
    a.mov(4, reg(0));
    a.add(5, 4, imm(64));
    a.adr(1, "there");
    a.add(2, 4, imm(0x400));
    a.str(2, 5, 32);
    a.str(1, 5, 36);
    a.str(4, 5, 0);                                                     // r4 of the other side
    a.mov(6, imm(0));
    for (int n = 0; n < 3; ++n) {
        a.mov(0, reg(4));
        a.mov(1, reg(5));
        a.bl("turn");
        a.ldr(0, 4, 128);
        a.add(6, 6, reg(0));
    }
    a.mov(0, reg(6));
    a.pop(0x4070);
    a.bx(14);
    arm("there");                                                       // counts 5, 6, 7 ... in the word behind the buffers, one for each turn
    a.mov(5, imm(5));
    a.label("there_again");
    a.str(5, 4, 128);
    a.add(5, 5, imm(1));
    a.add(0, 4, imm(64));
    a.mov(1, reg(4));
    a.bl("turn");
    a.b("there_again");

    r.program.name = isa == Isa::V4T ? "returns4" : "returns5";
    r.program.isa = isa;
    nue::legacy::arm::Segment s;
    s.name = "code";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    r.program.segments.push_back(std::move(s));
    for (const auto& [name, state] : named) r.at[name] = a.address(name) | state;
    for (const char* label : {"saved", "t_saved", "loop_middle"}) r.at[label] = a.address(label) | uint32_t(label[0] == 't');
    for (const char* f : {"tries", "t_tries", "outer", "add_three", "add_two", "with_ten", "long_loop", "here"}) r.program.functions.push_back({r.at[f], 0, f, false});
    return r;
}

}  // namespace returns_test
