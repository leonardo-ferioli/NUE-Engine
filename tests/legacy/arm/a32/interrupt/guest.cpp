// A program with interrupt handlers, as cartridges have them: work that keeps every register and flag busy, a handler that the console's firmware calls and that lets others
// interrupt it, and one that is entered as the processor does it and goes back by itself. It lies in the memory of hand.hpp; the words that the handlers count in are at
// 0x00100100.
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program program(const char* name, Isa isa) {
    constexpr uint32_t kBase = 0x00101000, kCounts = 0x00100100;
    A32Asm a(kBase);
    Program p;
    p.name = name;
    p.isa = isa;
    const auto arm = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here(), 0, label, false}); };
    const auto thumb = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here() | 1, 0, label, false}); };

    // work(times, seed): a sum over everything. Carries go from instruction to instruction, and a comparison waits for its branch over a block's end
    arm("work");
    a.push(0x5FF0);                                 // r4 to r12, lr
    a.mov(4, reg(1));
    a.add(5, 4, imm(0x11));
    a.add(6, 5, reg(4, LSL, 3));
    a.dp(EOR, 7, 6, reg(5, ROR, 7));
    a.mov(8, imm(3));
    a.add(9, 7, imm(0xFF00));
    a.mov(10, imm(0));
    a.mov(11, reg(0));
    a.mov(12, reg(6, LSR, 5));
    a.label("work_again");
    a.dp(ADD, 4, 4, reg(7), true);
    a.dp(ADC, 5, 5, reg(9, LSR, 3), true);
    a.dp(SBC, 6, 6, reg(4), true);
    a.dp(ADC, 10, 10, reg(12), true);
    a.b("work_carry", CS);
    a.dp(EOR, 7, 7, reg(6));
    a.b("work_on", VC);
    a.add(7, 7, imm(1));
    a.b("work_on");
    a.label("work_carry");
    a.dp(ADD, 9, 9, reg(10), false, MI);
    a.dp(ORR, 12, 12, imm(1), false, PL);
    a.label("work_on");
    a.mov(0, reg(4));
    a.mov(1, reg(10));
    a.mov(2, reg(12));
    a.adr(3, "t_mix", 1);
    a.mov(14, reg(15));
    a.bx(3);
    a.dp(EOR, 12, 0, reg(12, ROR, 9));
    a.subs(8, 8, imm(1));
    a.mov(8, imm(3), EQ);
    a.dp(ADD, 9, 9, reg(8), false, NE);
    a.subs(11, 11, imm(1));
    a.b("work_again", NE);
    a.add(0, 4, reg(5));
    a.add(0, 0, reg(6));
    a.add(0, 0, reg(7));
    a.add(0, 0, reg(9));
    a.add(0, 0, reg(10));
    a.add(0, 0, reg(12));
    a.pop(0x5FF0);
    a.bx(14);
    thumb("t_mix");                                 // (r0 + r1 four times) ^ r2, in a loop, so that interrupts find Thumb code as well
    a.t_push(0x10, true);
    a.t_mov(3, 4);
    a.t_mov(4, 0);
    a.label("mix_again");
    a.t_add3(4, 4, 0);
    a.t_add3(4, 4, 1);
    a.t_sub(3, 1);
    a.t_b("mix_again", NE);
    a.t_lsl(0, 4, 0);
    a.t_alu(Alu::EOR, 0, 2);
    a.t_pop(0x10, false);
    a.t_pop(0x08, false);
    a.t_bx(3);

    // handler(), called by the firmware in IRQ mode with r0 to r3, r12 and lr saved: counts, and lets others in while it is busy in system mode. As the libraries do it.
    arm("handler");
    a.mrs(3, true);
    a.push(0x4008);                                 // on the stack of IRQ mode
    a.msr_control(0x9F);                            // system mode, interrupts still off
    a.push(0x4010);
    a.ldr_value(4, kCounts);
    a.ldr(0, 4, 0);
    a.add(0, 0, imm(1));
    a.str(0, 4, 0);
    a.msr_control(0x1F);                            // now they may come
    a.mov(0, imm(5));
    a.bl("busy");
    a.ldr(1, 4, 4);
    a.add(1, 1, reg(0));
    a.msr_control(0x9F);
    a.str(1, 4, 4);
    a.pop(0x4010);
    a.msr_control(0x92);
    a.pop(0x4008);
    a.msr(9, 3, true);
    a.bx(14);
    arm("busy");                                    // 3 r0, slowly
    a.mov(1, imm(0));
    a.label("busy_again");
    a.add(1, 1, imm(3));
    a.subs(0, 0, imm(1));
    a.b("busy_again", NE);
    a.mov(0, reg(1));
    a.bx(14);

    // vector: entered like the vector of the processor, with lr = the interrupted place + 4. It goes back by itself, in one of two ways
    arm("vector");
    a.sub(14, 14, imm(4));
    a.push(0x500F);
    a.ldr_value(1, kCounts);
    a.ldr(0, 1, 8);
    a.add(0, 0, imm(1));
    a.str(0, 1, 8);
    a.tst(0, imm(1));
    a.b("vector_moves", EQ);
    a.ldm(13, 0x900F, Block::IA, true, true);       // ldmia sp!, {r0-r3, r12, pc}^
    a.label("vector_moves");
    a.pop(0x500F);
    a.dp(MOV, 15, 0, reg(14), true);                // movs pc, lr

    // forever: until the word at + 12 is set. The one loop of a title that never ends
    arm("forever");
    a.push(0x4010);
    a.ldr_value(4, kCounts);
    a.label("forever_again");
    a.mov(0, imm(2));
    a.bl("busy");
    a.ldr(0, 4, 12);
    a.cmp(0, imm(0));
    a.b("forever_again", EQ);
    a.pop(0x4010);
    a.bx(14);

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
    if (save(program("interrupt4", Isa::V4T), folder / "interrupt4", &error) && save(program("interrupt5", Isa::V5TE), folder / "interrupt5", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
