// Control flow by hand: what a random instruction does not show. The cases of ndskit's instruction test (program.hpp), with the assembler of these tests.
#include "a32/random/builder.hpp"

namespace random_guest {
namespace {

using namespace arm_test;
constexpr uint32_t r(uint32_t n) { return 1u << n; }
constexpr uint32_t kSp = 1u << 13, kLr = 1u << 14, kPc = 1u << 15;
constexpr const char* kKind = "control flow";

void calls(Builder& b, bool v5) {
    b.begin(kKind, "a loop", false, 0, r(1));
    b.label("loop");
    b.add(3, 3, reg(2));
    b.subs(1, 1, imm(1));
    b.b("loop", NE);
    b.bx(14);

    b.begin(kKind, "a subroutine", false, kSp);
    b.label("subroutine");
    b.add(3, 3, reg(1));
    b.dp(EOR, 0, 0, reg(3), true);
    b.bx(14);

    b.begin(kKind, "bl, push and pop", false, kSp);
    b.push(r(4) | kLr);
    b.mov(4, reg(1));
    b.bl("subroutine");
    b.add(1, 1, reg(4));
    b.bl("subroutine");
    if (v5) b.pop(r(4) | kPc);
    else { b.pop(r(4) | kLr); b.bx(14); }

    b.begin(kKind, "a call and a return with conditions", false, kSp);
    b.push(kLr);
    b.cmp(0, reg(1));
    b.bl("subroutine", LT);
    b.mov(2, imm(5), GE);
    b.pop(kLr);
    b.bx(14, EQ);
    b.add(2, 2, imm(1));
    b.bx(14);

    // The callee leaves the flags for its caller: whoever drops them because nobody in the callee reads them is wrong.
    b.begin(kKind, "a function that answers in the flags");
    b.label("compares");
    b.cmp(0, reg(1));
    b.bx(14);
    b.begin(kKind, "a caller that reads the flags of its callee", false, kSp);
    b.push(kLr);
    b.bl("compares");
    b.mov(2, imm(1), HI);
    b.mov(2, imm(2), LS);
    b.dp(ADC, 3, 3, reg(3), true);
    b.pop(kLr);
    b.bx(14);

    b.begin(kKind, "calls through a register", false, kSp);
    b.push(kLr);
    b.ldr_lit(12, "address of the subroutine");
    b.mov(14, reg(15));
    b.bx(12);
    b.ldr_lit(5, "address of the subroutine");
    if (v5) b.blx_reg(5);
    b.pop(kLr);
    b.bx(14);
    b.label("address of the subroutine");
    b.word_of("subroutine");

    b.begin(kKind, "a veneer: ldr r12, bx r12", false, kSp);
    b.ldr_lit(12, "address in the veneer");
    b.bx(12);
    b.label("address in the veneer");
    b.word_of("subroutine");

    b.begin(kKind, "a veneer: ldr pc", false, kSp);
    b.word(0xE51FF004);                                                     // ldr pc, [pc, #-4]
    b.word_of("subroutine");
}

void switches(Builder& b) {
    b.begin(kKind, "a switch: addls pc, pc, r0, lsl #2", false, 0, r(0));
    b.cmp(0, imm(3));
    b.dp(ADD, 15, 15, reg(0, LSL, 2), false, LS);
    b.b("switch, default");
    for (int n = 0; n < 4; ++n) b.b("switch, " + std::to_string(n));
    for (int n = 0; n < 4; ++n) {
        b.label("switch, " + std::to_string(n));
        b.mov(2, imm(10 + uint32_t(n)));
        b.bx(14);
    }
    b.label("switch, default");
    b.mov(2, imm(99));
    b.bx(14);

    b.begin(kKind, "a switch: a table of offsets", false, 0, r(0));
    b.and_(0, 0, imm(3));
    b.adr(3, "offsets");
    b.word(0xE7932100);                                                     // ldr r2, [r3, r0, lsl #2]
    b.word(0xE082F003);                                                     // add pc, r2, r3
    b.label("offsets");
    for (uint32_t n = 0; n < 4; ++n) b.word(16 + 8 * n);
    for (uint32_t n = 0; n < 4; ++n) {
        b.add(1, 1, imm(1u << n));
        b.bx(14);
    }

    // Metrowerks' Thumb switch: halfword offsets behind `add pc, r0`, at both places that the instruction can have in a word.
    for (const bool moved : {false, true}) {
        const std::string name = moved ? "thumb switch b, " : "thumb switch a, ";
        b.begin(kKind, name + "add pc, r0", true, 0, r(0));
        if (moved) b.half(0x46C0);                                          // nop
        b.t_cmp(0, 3);
        b.t_b(name + "default", HI);
        b.t_add3(0, 0, 0);
        b.t_add_any(0, 15);
        b.t_mem(Mem::LDRH, 0, 0, 6);
        b.t_lsl(0, 0, 16);
        b.t_asr(0, 0, 16);
        b.t_add_any(15, 0);
        for (uint32_t n = 0; n < 4; ++n) b.half(6 + 4 * n);                 // from pc, which reads 4 behind the add; the four cases begin 8 behind it
        for (uint32_t n = 0; n < 4; ++n) {
            b.t_mov(2, 10 + n);
            b.t_bx(14);
        }
        b.label(name + "default");
        b.t_mov(2, 99);
        b.t_bx(14);
    }
}

void two_states(Builder& b, bool v5) {
    b.begin(kKind, "a Thumb subroutine", true);
    b.label("thumb subroutine");
    b.t_add3(1, 1, 2);
    b.t_bx(14);
    if (v5) {
        b.begin(kKind, "blx to Thumb", false, kSp);
        b.push(kLr);
        b.blx("thumb subroutine");
        b.pop(kPc);
        b.begin(kKind, "Thumb bl, and blx to ARM", true, kSp);
        b.t_push(0, true);
        b.t_bl("thumb subroutine");
        b.t_blx("subroutine");
        b.t_pop(0, true);
    }
    b.begin(kKind, "bx to Thumb and back", false, kSp);
    b.push(kLr);
    b.ldr_lit(3, "address of the thumb subroutine");
    b.mov(14, reg(15));
    b.bx(3);
    b.pop(kLr);
    b.bx(14);
    b.label("address of the thumb subroutine");
    b.word_of("thumb subroutine", 1);

    b.begin(kKind, "bx pc from Thumb", true);
    b.t_bx(15);
    b.half(0x46C0);
    b.add(0, 0, imm(7));
    b.bx(14);

    b.begin(kKind, "Thumb push and the way back", true, kSp);
    b.t_push(r(4) | r(5), true);
    b.t_mov(4, 3);
    b.t_add3(0, 0, 4);
    if (v5) b.t_pop(r(4) | r(5), true);
    else {                                                                  // the ARMv4T cannot change the state in a pop
        b.t_pop(r(4) | r(5), false);
        b.t_pop(r(3), false);
        b.t_bx(3);
    }

    b.begin(kKind, "a Thumb loop", true, 0, r(1));
    b.label("thumb loop");
    b.t_add3(2, 2, 3);
    b.t_sub(1, 1);
    b.t_b("thumb loop", NE);
    b.t_bx(14);

    b.begin(kKind, "a Thumb literal and adr", true);
    b.t_ldr_lit(0, "thumb literal");
    b.t_adr(1, "thumb literal");
    b.t_bx(14);
    b.align(4);
    b.label("thumb literal");
    b.word(0x12345678);
}

// Modes and their registers. All of them begin in system mode.
void modes(Builder& b) {
    const auto into = [&](uint32_t mode) {                                  // the status register is in r0 before, and the new one goes through r1
        b.mrs(0);
        b.dp(BIC, 1, 0, imm(0x1F));
        b.orr(1, 1, imm(mode));
        b.msr(1, 1);
    };
    b.begin(kKind, "the registers of IRQ mode").any_mode = false;
    into(0x12);
    b.mov(2, reg(13));
    b.mov(3, reg(14));
    b.mov(13, reg(4));
    b.msr(9, 5, true);
    b.mrs(6, true);
    b.msr(1, 0);
    b.mov(7, reg(13));
    b.bx(14);

    b.begin(kKind, "the registers of FIQ mode").any_mode = false;
    b.mov(9, imm(0x55));
    into(0x11);
    b.mov(2, reg(9));
    b.mov(8, imm(0x77));
    b.msr(1, 0);
    b.mov(3, reg(8));
    b.bx(14);

    b.begin(kKind, "user mode cannot leave").any_mode = false;
    into(0x10);
    b.msr_control(0x13);
    b.mrs(2);
    b.bx(14);

    b.begin(kKind, "user registers from supervisor mode", false, r(5)).any_mode = false;
    into(0x13);
    b.stm(5, 0x7F00, Block::IA, false, true);
    b.mov(13, reg(5));
    b.stm(13, 0x6003, Block::DB, true, true);                               // the base is r13 of supervisor mode, and the ARMv4 moves the one of user mode
    b.mov(6, reg(13));
    b.msr(1, 0);
    b.mov(7, reg(13));
    b.bx(14);

    b.begin(kKind, "a return from an exception").any_mode = false;
    b.add(3, 14, imm(4));
    into(0x12);
    b.msr(15, 0, true);
    b.mov(14, reg(3));
    b.subs(15, 14, imm(4));

    b.begin(kKind, "a return from an exception that loads pc", false, r(5)).any_mode = false;
    b.str(14, 5);
    into(0x12);
    b.dp(ORR, 2, 0, imm(0x80000000));
    b.msr(9, 2, true);
    b.word(0xE8F58000);                                                     // ldm r5!, {pc}^
}

}  // namespace

void control_flow(Builder& b, bool v5) {
    calls(b, v5);
    switches(b);
    two_states(b, v5);
    modes(b);
}

}  // namespace random_guest
