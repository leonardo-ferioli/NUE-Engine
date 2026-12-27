// A guest that seldom comes back the way it went, as assembly and the libraries of games do it. It lies in the memory of hand.hpp. Each function that is to be repeated often
// calls the host at 0x0F000000 where it is deepest.
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program program(const char* name, Isa isa) {
    constexpr uint32_t kBase = 0x00101000;
    A32Asm a(kBase);
    Program p;
    p.name = name;
    p.isa = isa;
    const auto arm = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here(), 0, label, false}); };
    const auto thumb = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here() | 1, 0, label, false}); };
    const auto host = [&] { a.ldr_value(12, 0x0F000000); a.mov(14, reg(15)); a.bx(12); };

    // ---- setjmp and longjmp in its two forms: with lr, and straight into pc, which leaves lr as it was
    arm("save");                                    // int save(uint32_t* buffer)
    a.stm(0, 0x6FF0);
    a.mov(0, imm(0));
    a.bx(14);
    arm("jump");                                    // void jump(uint32_t* buffer, int value)
    a.mov(2, reg(0));
    a.mov(0, reg(1));
    a.ldm(2, 0x6FF0);
    a.bx(14);
    arm("jump_straight");
    a.mov(2, reg(0));
    a.mov(0, reg(1));
    a.ldm(2, 0xAFF0);

    // tries(buffer, count, value): count times over three frames, once by each form. value * count
    arm("tries");
    a.push(0x41F0);
    a.mov(4, reg(0));
    a.mov(5, reg(1));
    a.mov(6, imm(0));
    a.mov(7, reg(2));
    a.label("tries_again");
    a.mov(0, reg(4));
    a.bl("save");                                   // tries + 24: run.cpp counts on that
    a.cmp(0, imm(0));
    a.b("tries_caught", NE);
    a.mov(0, reg(4));
    a.mov(1, reg(7));
    a.and_(2, 5, imm(1));
    a.sub(13, 13, imm(8));                          // room for arguments: this call has another stack pointer than the one of save
    a.bl("one");
    a.add(13, 13, imm(8));                          // never
    a.mov(6, imm(0xFF000000));
    a.label("tries_caught");
    a.add(6, 6, reg(0));
    a.subs(5, 5, imm(1));
    a.b("tries_again", NE);
    a.mov(0, reg(6));
    a.pop(0x41F0);
    a.bx(14);
    arm("one");
    a.push(0x4010);
    a.bl("two");
    a.pop(0x4010);
    a.bx(14);
    arm("two");
    a.push(0x4030);
    a.sub(13, 13, imm(16));
    a.bl("three");
    a.add(13, 13, imm(16));
    a.pop(0x4030);
    a.bx(14);
    arm("three");
    a.push(0x4070);
    a.mov(4, reg(0));
    a.mov(5, reg(1));
    a.mov(6, reg(2));
    host();
    a.mov(0, reg(4));
    a.mov(1, reg(5));
    a.cmp(6, imm(0));
    a.b("three_straight", NE);
    a.bl("jump");
    a.word(0xFFFFFFFF);                             // nobody comes back there
    a.label("three_straight");
    a.bl("jump_straight");
    a.word(0xFFFFFFFF);

    // ---- pops(count): middle is called and never goes on, because inner returns for it. 5 * count
    arm("pops");
    a.push(0x4030);
    a.mov(4, reg(0));
    a.mov(5, imm(0));
    a.label("pops_again");
    a.bl("middle");
    a.add(5, 5, reg(0));
    a.subs(4, 4, imm(1));
    a.b("pops_again", NE);
    a.mov(0, reg(5));
    a.pop(0x4030);
    a.bx(14);
    arm("middle");
    a.push(0x40F0);
    a.bl("inner");
    a.mov(0, imm(0xFF000000));
    a.pop(0x40F0);
    a.bx(14);
    arm("inner");
    a.push(0x4000);
    host();
    a.mov(0, imm(5));
    a.add(13, 13, imm(4));                          // its own frame, and then middle's
    a.pop(0x40F0);
    a.bx(14);

    // ---- states(count): two functions of the kind that menus and actors are written as. Each calls `leaves`, which throws the caller's frame away and goes to the other.
    // It counts in r8, and what comes out is 1 for each time in the first and 100 for each time in the second.
    arm("states");
    a.push(0x4300);
    a.mov(8, reg(0));
    a.mov(9, imm(0));
    a.bl("state_a");
    a.mov(0, reg(9));
    a.pop(0x4300);
    a.bx(14);
    arm("state_a");
    a.push(0x4010);
    a.add(9, 9, imm(1));
    a.adr(4, "state_b");
    a.bl("leaves");
    a.mov(9, imm(0xFF000000));
    a.pop(0x4010);
    a.bx(14);
    arm("state_b");
    a.push(0x4010);
    a.add(9, 9, imm(100));
    a.adr(4, "state_a");
    a.bl("leaves");
    a.mov(9, imm(0xFF000000));
    a.pop(0x4010);
    a.bx(14);
    arm("leaves");
    host();                                         // it does not need its own lr
    a.mov(1, reg(4));
    a.pop(0x4010);
    a.subs(8, 8, imm(1));
    a.bx(14, EQ);
    a.bx(1);

    // ---- threads(room, turns): three threads that count, each in a function of its own and one call deep, and give way after each step to the next one. The scheduler is the
    // game's, and saves and loads as the SDK of the Nintendo DS does. room: 4 words for the list (which one runs; a word for each of the results), 40 bytes for each thread, and
    // from + 0x400 on the stacks of the second and third. Gives back when the first has had its turns: its own count, and the others are in memory.
    arm("threads");
    a.push(0x4FF0);
    a.mov(11, reg(0));
    a.mov(10, reg(1));
    a.mov(0, imm(0));
    a.str(0, 11, 0);
    a.str(0, 11, 4);
    a.str(0, 11, 8);
    a.str(0, 11, 12);
    for (uint32_t n = 1; n < 3; ++n) {              // a thread that has not run yet: r4 to r11, sp, and its first function in the place of lr
        const uint32_t at = 16 + n * 40;
        a.add(1, 11, imm(at));
        a.str(11, 1, 28);                           // its r11
        a.add(2, 11, imm(0x400 + n * 0x400));
        a.str(2, 1, 32);
        a.adr(2, n == 1 ? "second" : "third");
        a.str(2, 1, 36);
    }
    a.label("first");
    a.mov(0, imm(1));
    a.bl("counts");
    a.bl("pause");
    a.subs(10, 10, imm(1));
    a.b("first", NE);
    a.ldr(0, 11, 4);
    a.pop(0x4FF0);
    a.bx(14);
    arm("second");
    a.mov(0, imm(2));
    a.bl("counts_and_pauses");
    a.b("second");
    arm("third");
    a.mov(0, imm(3));
    a.bl("counts_and_pauses");
    a.b("third");
    arm("counts_and_pauses");                       // gives way in the middle, so that a call of the thread's waits meanwhile
    a.push(0x4010);
    a.mov(4, reg(0));
    a.bl("counts");
    a.bl("pause");
    a.mov(0, reg(4));
    a.bl("counts");
    a.pop(0x4010);
    a.bx(14);
    arm("counts");                                  // word r0 of the list + 1
    a.mem(Mem::LDR, 2, 11, reg(0, LSL, 2));
    a.add(2, 2, imm(1));
    a.mem(Mem::STR, 2, 11, reg(0, LSL, 2));
    a.bx(14);
    arm("pause");
    a.push(0x4010);
    a.ldr(4, 11, 0);
    a.mov(1, imm(40));
    a.mla(0, 4, 1, 11);
    a.add(0, 0, imm(16));
    a.bl("save");
    a.cmp(0, imm(0));
    a.b("goes_on", NE);
    a.add(4, 4, imm(1));
    a.cmp(4, imm(3));
    a.mov(4, imm(0), EQ);
    a.str(4, 11, 0);
    host();
    a.mov(1, imm(40));
    a.mla(0, 4, 1, 11);
    a.add(0, 0, imm(16));
    a.mov(1, imm(1));
    a.bl("jump");
    a.word(0xFFFFFFFF);
    a.label("goes_on");
    a.pop(0x4010);
    a.bx(14);

    // ---- deep(n): n calls of a function that uses every register there is. The sum of 1 to n
    arm("deep");
    a.push(0x4FF0);
    a.mov(4, reg(0));
    host();
    a.mov(0, imm(0));
    a.subs(5, 4, imm(1));
    a.mov(0, reg(5), PL);
    a.bl("deep", PL);
    a.add(0, 0, reg(4));
    a.pop(0x4FF0);
    a.bx(14);

    // ---- from Thumb: t_tries(buffer) = 30 + 7, over a veneer and a Thumb frame
    thumb("t_tries");
    a.t_push(0x10, true);
    a.t_lsl(4, 0, 0);
    a.t_bl("t_save");
    a.t_cmp(0, 0);
    a.t_b("t_tries_caught", NE);
    a.t_lsl(0, 4, 0);
    a.t_bl("t_throws");
    a.label("t_tries_caught");
    a.t_add(0, 30);
    a.t_pop(0x10, false);
    a.t_pop(0x02, false);
    a.t_bx(1);
    thumb("t_throws");
    a.t_push(0, true);
    a.t_mov(1, 7);
    a.t_bl("t_jump");
    a.t_pop(0x02, false);
    a.t_bx(1);
    thumb("t_save");
    a.t_bx(15);
    a.half(0x46C0);
    a.b("save");
    thumb("t_jump");
    a.t_bx(15);
    a.half(0x46C0);
    a.b("jump");

    Segment s;
    s.name = "code";
    s.address = kBase;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    if (save(program("landing4", Isa::V4T), folder / "landing4", &error) && save(program("landing5", Isa::V5TE), folder / "landing5", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
