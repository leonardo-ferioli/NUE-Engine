// Words assembled with clang and read back with llvm-objdump (research notes of the 32-bit processors, section 11).
#include "a32/instr.hpp"
#include "a64/insn.hpp"
#include "nue_test.h"

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a32::Instr;
using a32::Op;
using a32::Shift;

static Instr arm(uint32_t w, Isa isa = Isa::V4T, uint32_t pc = 0x1000) { return a32::decode_arm(pc, w, isa); }
static Instr thumb(uint16_t h, uint16_t second = 0, Isa isa = Isa::V4T, uint32_t pc = 0x1000) { return a32::decode_thumb(pc, h, second, isa); }

TEST_CASE(arm_state) {
    Instr i = arm(0xE0900001);                                  // adds r0, r0, r1
    CHECK(i.op == Op::Add && i.s && i.rd == 0 && i.rn == 0 && i.rm == 1 && i.shift == Shift::None);
    i = arm(0xE1B00020);                                        // movs r0, r0, lsr #32
    CHECK(i.op == Op::Mov && i.s && i.shift == Shift::Lsr && i.amount == 32);
    i = arm(0xE1B00060);                                        // movs r0, r0, rrx
    CHECK(i.shift == Shift::Rrx);
    i = arm(0xE1B00211);                                        // movs r0, r1, lsl r2
    CHECK(i.rs == 2 && i.rm == 1 && i.shift == Shift::Lsl);
    i = arm(0xE0810392);                                        // umull r0, r1, r2, r3
    CHECK(i.op == Op::Umull && i.rd == 0 && i.rd2 == 1 && i.rm == 2 && i.rs == 3);
    i = arm(0xE0E10392);                                        // smlal r0, r1, r2, r3
    CHECK(i.op == Op::Smlal);
    i = arm(0xE0203291);                                        // mla r0, r1, r2, r3
    CHECK(i.op == Op::Mla && i.rm == 1 && i.rs == 2 && i.rn == 3);
    i = arm(0xE1020091);                                        // swp r0, r1, [r2]
    CHECK(i.op == Op::Swp && i.rn == 2 && i.rm == 1);
    i = arm(0xE1F100B2);                                        // ldrh r0, [r1, #2]!
    CHECK(i.op == Op::Ldrh && i.pre && i.writeback && i.imm == 2);
    i = arm(0xE0D100D1);                                        // ldrsb r0, [r1], #1
    CHECK(i.op == Op::Ldrsb && !i.pre && i.writeback && i.imm == 1);
    i = arm(0xE19100F2);                                        // ldrsh r0, [r1, r2]
    CHECK(i.op == Op::Ldrsh && i.rm == 2 && !i.has_imm);
    i = arm(0xE8A0001E);                                        // stmia r0!, {r1-r4}
    CHECK(i.op == Op::Stm && i.list == 0x1E && i.writeback && i.add && !i.pre);
    i = arm(0xE25EF004);                                        // subs pc, lr, #4
    CHECK(i.op == Op::Sub && i.s && i.rd == 15 && i.writes_pc());
    i = arm(0xE8FD800F);                                        // ldmfd sp!, {r0-r3, pc}^
    CHECK(i.op == Op::Ldm && i.user && i.writes_pc());
    i = arm(0xE321F01F);                                        // msr cpsr_c, #0x1F
    CHECK(i.op == Op::Msr && i.fields == 1 && i.imm == 0x1F && !i.saved);
    i = arm(0xE14F0000);                                        // mrs r0, spsr
    CHECK(i.op == Op::Mrs && i.saved);
    i = arm(0xEAFFFFFE);
    CHECK(i.op == Op::B && i.target == 0x1000);
    i = arm(0xEF060000);
    CHECK(i.op == Op::Svc && i.imm == 0x060000);
    i = arm(0xE59FC0E8);                                        // ldr r12, [pc, #0xE8]
    CHECK(i.op == Op::Ldr && i.rn == 15 && i.imm == 0xE8);
}
TEST_CASE(profiles) {
    CHECK(arm(0xE16F0F11).op == Op::Undefined && arm(0xE16F0F11, Isa::V5TE).op == Op::Clz);
    CHECK(arm(0xE12FFF33).op == Op::Undefined && arm(0xE12FFF33, Isa::V5TE).op == Op::Blx);
    CHECK(arm(0xE1C200D8).op == Op::Undefined && arm(0xE1C200D8, Isa::V5TE).op == Op::Ldrd);
    Instr i = arm(0xEE1D0F70, Isa::V6K);                        // mrc p15, 0, r0, c13, c0, 3
    CHECK(i.op == Op::Mrc && i.cp == 15 && i.crn == 13 && i.crm == 0 && i.op2 == 3);
    CHECK(arm(0xEE1D0F70).op == Op::Undefined);
    CHECK(thumb(0x4798).op == Op::Undefined && thumb(0x4798, 0, Isa::V5TE).op == Op::Blx);
}
TEST_CASE(thumb_state) {
    Instr i = thumb(0xB510);                                    // push {r4, lr}
    CHECK(i.op == Op::Stm && i.list == 0x4010 && i.pre && !i.add && i.writeback && i.rn == 13);
    i = thumb(0xBD10);                                          // pop {r4, pc}
    CHECK(i.op == Op::Ldm && i.list == 0x8010 && i.writes_pc());
    i = thumb(0x1889);                                          // add r1, r1, r2
    CHECK(i.op == Op::Add && i.s && i.rd == 1 && i.rn == 1 && i.rm == 2);
    i = thumb(0xD1FC, 0, Isa::V4T, 0x106);                      // bne 0x102
    CHECK(i.op == Op::B && i.cond == 1 && i.target == 0x103);
    i = thumb(0xF000, 0xF803, Isa::V4T, 0x10A);                 // bl 0x114
    CHECK(i.op == Op::Bl && i.size == 4 && i.target == 0x115);
    i = thumb(0xF000, 0x0000);
    CHECK(i.op == Op::BlFirst && i.size == 2);
    i = thumb(0x46C0);                                          // mov r8, r8
    CHECK(i.op == Op::Mov && !i.s && i.rd == 8 && i.rm == 8);
    i = thumb(0x4778);                                          // bx pc
    CHECK(i.op == Op::Bx && i.rm == 15);
    i = thumb(0xDF06);
    CHECK(i.op == Op::Svc && i.imm == 6);
    i = thumb(0x4801, 0, Isa::V4T, 0x102);                      // ldr r0, [pc, #4]: the word at align(0x106, 4) + 4
    CHECK(i.op == Op::Ldr && i.target == 0x108);
}
TEST_CASE(sixty_four) {
    using namespace nue::legacy::arm::tool::a64;
    const struct { uint32_t word; A64Op op; } words[] = {
        {0xA9BE7BFD, A64Op::STP_LDP_gen}, {0xAA0103F3, A64Op::ORR_shift}, {0xB0000000, A64Op::ADRP}, {0x91010000, A64Op::ADD_imm}, {0xD28002A1, A64Op::MOVZ}, {0xD40004E1, A64Op::SVC},
        {0xF9400042, A64Op::STRx_LDRx_imm_2}, {0xD65F03C0, A64Op::RET}, {0xD61F0220, A64Op::BR}, {0xD53BD060, A64Op::MRS}, {0x885FFC00, A64Op::LDAXR}, {0x8800FC00, A64Op::STLXR},
        {0x3DC00000, A64Op::LDR_imm_fpsimd_2}, {0xD503201F, A64Op::NOP}, {0xB8200000, A64Op::LDADD},
    };
    for (const auto& w : words) { const Insn i = decode(0, w.word); if (!i.is(w.op)) std::printf("  %08x is %s\n", w.word, format(i).c_str()); CHECK(i.is(w.op)); }
    CHECK_EQ(decode(0x14, 0xB0000000).target(), 0x1000);
    CHECK_EQ(decode(0x50, 0x14000000).target(), 0x50);
    CHECK_EQ(decode(0x40, 0x97FFFFFF).target(), 0x3C);
    CHECK(!decode(0, 0).valid());
}

TEST_MAIN_BEGIN
RUN(arm_state);
RUN(profiles);
RUN(thumb_state);
RUN(sixty_four);
TEST_MAIN_END
