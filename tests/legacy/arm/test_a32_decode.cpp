// The records of single words, field by field: what analysis and emission live from. The words were assembled with clang or read by llvm-objdump. Every word and its text:
// test_a32_decode_thumb.cpp and test_a32_decode_words.cpp.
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
    const struct { uint32_t word; Op op; } v5[] = {
        {0xE16F0F11, Op::Clz}, {0xE12FFF33, Op::Blx}, {0xE1C200D8, Op::Ldrd}, {0xE0C200F8, Op::Strd}, {0xE1200071, Op::Bkpt}, {0xF5D0F020, Op::Pld}, {0xFA000000, Op::Blx},
        {0xE1020051, Op::Qadd}, {0xE1220051, Op::Qsub}, {0xE1420051, Op::Qdadd}, {0xE1620051, Op::Qdsub}, {0xE1003281, Op::Smla}, {0xE16002E1, Op::Smul}, {0xE1203281, Op::Smlaw},
        {0xE12002A1, Op::Smulw}, {0xE14103C2, Op::Smlalxy}, {0xEE070F90, Op::Mcr}, {0xEE190F11, Op::Mrc}, {0xEC410F05, Op::Mcrr}, {0xEC510F05, Op::Mrrc}, {0xEE030E44, Op::Cdp},
        {0xED905E01, Op::Ldc}, {0xED805E01, Op::Stc},
    };
    for (const auto& w : v5) {
        CHECK(arm(w.word).op == Op::Undefined);
        CHECK(arm(w.word, Isa::V5TE).op == w.op);
        CHECK(arm(w.word, Isa::V6K).op == w.op);
    }
    // of the ARMv6: uxtb rev ldrex uadd8 umaal bxj cps clrex
    for (const uint32_t w : {0xE6EF0071u, 0xE6BF0F31u, 0xE1910F9Fu, 0xE6510F92u, 0xE0410392u, 0xE12FFF21u, 0xF1080080u, 0xF57FF01Fu}) CHECK(arm(w, Isa::V5TE).op == Op::Undefined);
    // of the ARMv6T2 and later: movw movt bfc ubfx mls ldrht sdiv dmb
    for (const uint32_t w : {0xE3000001u, 0xE3400001u, 0xE7C0001Fu, 0xE7E00050u, 0xE0603291u, 0xE0F100B2u, 0xE710F110u, 0xF57FF05Fu}) CHECK(arm(w, Isa::V6K).op == Op::Undefined);
    // Condition 15 is no condition: add ldrb msr svc mcr2 pldw
    for (const uint32_t w : {0xF0800000u, 0xF4F00000u, 0xF320F000u, 0xFF000000u, 0xFE070F90u, 0xF591F000u}) CHECK(arm(w).op == Op::Undefined && arm(w, Isa::V5TE).op == Op::Undefined);
    Instr i = arm(0xEE1D0F70, Isa::V6K);                        // mrc p15, 0, r0, c13, c0, 3
    CHECK(i.op == Op::Mrc && i.cp == 15 && i.crn == 13 && i.crm == 0 && i.op2 == 3 && i.rd == 0 && !i.s);
    i = arm(0xE12FFF21, Isa::V6K);                              // bxj r1: a bx where nobody has switched Jazelle on
    CHECK(i.op == Op::Bx && i.rm == 1);
    CHECK(thumb(0x4798).op == Op::Undefined && thumb(0x4798, 0, Isa::V5TE).op == Op::Blx);
    CHECK(thumb(0xBE01).op == Op::Undefined && thumb(0xBE01, 0, Isa::V5TE).op == Op::Bkpt);
    CHECK(thumb(0xB2C0, 0, Isa::V5TE).op == Op::Undefined);     // uxtb
    CHECK(thumb(0xBF00, 0, Isa::V6K).op == Op::Undefined && thumb(0xB100, 0, Isa::V6K).op == Op::Undefined);        // nop and cbz of the ARMv6T2
}
TEST_CASE(dsp) {
    Instr i = arm(0xE14103C2, Isa::V5TE);                       // smlalbt r0, r1, r2, r3
    CHECK(i.op == Op::Smlalxy && i.rd == 0 && i.rd2 == 1 && i.rm == 2 && i.rs == 3 && !i.x && i.y);
    i = arm(0xE10032A1, Isa::V5TE);                             // smlatb r0, r1, r2, r3
    CHECK(i.op == Op::Smla && i.rd == 0 && i.rm == 1 && i.rs == 2 && i.rn == 3 && i.x && !i.y && !i.s);
    i = arm(0xE16002E1, Isa::V5TE);                             // smultt r0, r1, r2
    CHECK(i.op == Op::Smul && i.x && i.y && i.rn < 0);
    i = arm(0xE12032C1, Isa::V5TE);                             // smlawt r0, r1, r2, r3
    CHECK(i.op == Op::Smlaw && !i.x && i.y && i.rn == 3);
    i = arm(0xE12002A1, Isa::V5TE);                             // smulwb r0, r1, r2: bit 5 tells it from smlaw, and is no x
    CHECK(i.op == Op::Smulw && !i.x && !i.y && i.rn < 0);
    i = arm(0xE1420051, Isa::V5TE);                             // qdadd r0, r1, r2: r1 + 2 * r2
    CHECK(i.op == Op::Qdadd && i.rd == 0 && i.rm == 1 && i.rn == 2);
}
TEST_CASE(coprocessors) {
    Instr i = arm(0xEE17FF7A, Isa::V5TE);                       // mrc p15, 0, r15, c7, c10, 3: into the flags, and pc is not written
    CHECK(i.op == Op::Mrc && i.rd == 15 && i.s && !i.writes_pc());
    i = arm(0xEC410F05, Isa::V6K);                              // mcrr p15, 0, r0, r1, c5
    CHECK(i.op == Op::Mcrr && i.rd == 0 && i.rd2 == 1 && i.cp == 15 && i.op1 == 0 && i.crm == 5);
    i = arm(0xEE231F45, Isa::V5TE);                             // cdp p15, 2, c1, c3, c5, 2
    CHECK(i.op == Op::Cdp && i.op1 == 2 && i.crd == 1 && i.crn == 3 && i.crm == 5 && i.op2 == 2 && i.rd < 0);
    i = arm(0xED715E02, Isa::V5TE);                             // ldcl p14, c5, [r1, #-8]!
    CHECK(i.op == Op::Ldc && i.wide && i.crd == 5 && i.rn == 1 && i.pre && !i.add && i.writeback && i.imm == 8);
    i = arm(0xEC815E04, Isa::V5TE);                             // stc p14, c5, [r1], {4}: a number for the coprocessor, and the base stays
    CHECK(i.op == Op::Stc && !i.pre && !i.writeback && i.imm == 4);
    CHECK(arm(0xEE070790, Isa::V5TE).why && arm(0xEE300A81, Isa::V5TE).why);        // mcr p7 and vadd.f32: there are no such coprocessors
}
// Registers that the text does not name, and the places that pc leads to.
TEST_CASE(implicit_registers) {
    CHECK(arm(0xEB000000).rd == 14 && arm(0xEA000000).rd < 0);
    CHECK(arm(0xFB000000, Isa::V5TE).rd == 14 && arm(0xFB000000, Isa::V5TE).target == 0x100B);                      // the H bit: half a word further, in Thumb state
    CHECK(arm(0xE12FFF33, Isa::V5TE).rd == 14 && arm(0xE12FFF13).rd < 0);
    CHECK(thumb(0xF000, 0xF800).rd == 14 && thumb(0xF000, 0xE800, Isa::V5TE).rd == 14 && thumb(0x4798, 0, Isa::V5TE).rd == 14);
    Instr i = thumb(0xF7FF, 0, Isa::V4T, 0x3000);               // a first half alone: lr = 0x3004 - 0x1000
    CHECK(i.op == Op::BlFirst && i.rd == 14 && i.imm == 0x2004 && !i.writes_pc());
    i = thumb(0xF802);
    CHECK(i.op == Op::BlSecond && i.rd == 14 && i.rn == 14 && i.imm == 4);
    i = thumb(0xE802, 0, Isa::V5TE);
    CHECK(i.op == Op::BlxSecond && i.rd == 14 && i.rn == 14 && i.imm == 4 && thumb(0xE803, 0, Isa::V5TE).op == Op::Undefined);
    i = thumb(0xF000, 0xE804, Isa::V5TE, 0x1002);               // blx from an address that is no multiple of 4: its target is one
    CHECK(i.op == Op::Blx && i.size == 4 && i.target == 0x100C && i.raw == 0xE804F000);
    CHECK(thumb(0xF000, 0xE804, Isa::V4T).op == Op::BlFirst && thumb(0xF000, 0xE805, Isa::V5TE).op == Op::BlFirst);

    i = thumb(0x44A6);                                          // add lr, r4
    CHECK(i.op == Op::Add && !i.s && i.rd == 14 && i.rn == 14 && i.rm == 4);
    i = thumb(0x4487);                                          // add pc, r0
    CHECK(i.rd == 15 && i.rn == 15 && i.rm == 0 && i.writes_pc());
    i = thumb(0x46F7);                                          // mov pc, lr
    CHECK(i.op == Op::Mov && i.rd == 15 && i.rm == 14 && i.writes_pc());
    i = thumb(0x4577);                                          // cmp r7, lr
    CHECK(i.op == Op::Cmp && i.rd < 0 && i.rn == 7 && i.rm == 14);
    i = thumb(0xA102, 0, Isa::V4T, 0x1002);                     // add r1, pc, #8: from pc without its bit 1
    CHECK(i.op == Op::Add && i.rd == 1 && i.rn == 15 && i.imm == 8 && i.target == 0x100C);
    i = thumb(0xAA02);                                          // add r2, sp, #8
    CHECK(i.rd == 2 && i.rn == 13 && i.imm == 8 && i.target == a32::kUnknown);
    i = thumb(0xB082);                                          // sub sp, #8
    CHECK(i.op == Op::Sub && i.rd == 13 && i.rn == 13 && i.imm == 8);

    i = arm(0xE51F0008);                                        // ldr r0, [pc, #-8]: itself
    CHECK(i.target == 0x1000 && i.rn == 15);
    i = arm(0xE51FF004);                                        // ldr pc, [pc, #-4]: the word after it holds where the jump goes
    CHECK(i.target == 0x1004 && i.writes_pc());
    CHECK(arm(0xE1DF00B4).target == 0x100C && arm(0xE1CF00D8, Isa::V5TE).target == 0x1010);
    CHECK(arm(0xE58F0004).target == a32::kUnknown && arm(0xE79F0001).target == a32::kUnknown);
    CHECK(arm(0xE24F0010).target == 0xFF8 && arm(0xE29F0010).target == a32::kUnknown);
}
TEST_CASE(helpers) {
    CHECK(arm(0xE5910000).loads() && !arm(0xE5910000).stores() && arm(0xE1C200D8, Isa::V5TE).loads() && arm(0xE5810000).stores() && arm(0xE0C200F8, Isa::V5TE).stores());
    CHECK(!arm(0xE8910001).loads() && !arm(0xE1020091).loads() && !arm(0xE1020091).stores());                     // ldm and swp have groups of their own
    CHECK(arm(0xE1510000).compares() && arm(0xE1510000).data() && !arm(0xE0510000).compares() && !arm(0xE0000291).data());
    CHECK(arm(0xE1110000).logical() && arm(0xE1E00000).logical() && arm(0xE1C10000).logical() && !arm(0xE1510000).logical() && !arm(0xE0A10000).logical());
    CHECK(arm(0xEA000000).end() == 0x1004 && arm(0xEA000000).pc_read() == 0x1008 && thumb(0x4770).end() == 0x1002 && thumb(0x4770).pc_read() == 0x1004);
    CHECK(thumb(0xF000, 0xF800).end() == 0x1004);
    for (const uint32_t w : {0xEA000000u, 0xE12FFF1Eu, 0xE1A0F00Eu, 0xE51FF004u, 0xE8BD8000u, 0xE08FF100u, 0xE7F000F0u}) CHECK(arm(w).writes_pc());
    for (const uint32_t w : {0xEB000000u, 0xEF000000u, 0xE58DF000u, 0xE92D8000u, 0xE8BD4000u, 0xE15F0000u, 0xE12FFF33u}) CHECK(!arm(w, Isa::V5TE).writes_pc());        // str pc, push {pc}, cmp pc, blx
}
// What the table takes and nothing defines: each rule, and beside it the nearest word that is an instruction.
TEST_CASE(refusals) {
    const struct { uint32_t no, yes; } words[] = {
        {0xE8B00000, 0xE8B00001}, {0xE8800000, 0xE8800001}, {0xE89F0001, 0xE89E0001}, {0xE88F0001, 0xE88E0001},                             // a block of nothing, a block at pc
        {0xE00F0291, 0xE00E0291}, {0xE0000F91, 0xE0000E91}, {0xE000029F, 0xE000029E}, {0xE020F291, 0xE020E291}, {0xE0800291, 0xE0810291},   // pc in a product, one register for 64 bits
        {0xE5BF1004, 0xE59F1004}, {0xE49F1004, 0xE49E1004}, {0xE791000F, 0xE791000E}, {0xE5D1F000, 0xE5D1E000}, {0xE4B1F004, 0xE4B1E004}, {0xE5C1F000, 0xE581F000},
        {0xE1C110D0, 0xE1C120D0}, {0xE1C1E0D0, 0xE1C1C0D0}, {0xE0E200B8, 0xE0C200B8}, {0xE1D1F0B2, 0xE1D1E0B2},                             // pairs, user mode, a halfword into pc
        {0xE101F092, 0xE101E092}, {0xE10F0092, 0xE10E0092}, {0xE101009F, 0xE101009E}, {0xE16FFF11, 0xE16FEF11}, {0xE16F0F1F, 0xE16F0F1E},
        {0xE102F051, 0xE102E051}, {0xE10F1052, 0xE10E1052}, {0xE100F281, 0xE100E281}, {0xE1400382, 0xE1410382},
        {0xE12FFF3F, 0xE12FFF3E}, {0x01200071, 0xE1200071}, {0xE10FF000, 0xE10FE000}, {0xE121F00F, 0xE121F00E}, {0xE120F000, 0xE121F000}, {0xE360F000, 0xE361F000},
        {0xE1A00F11, 0xE1A00E11}, {0xEE07FF9A, 0xEE07EF9A}, {0xEC500F05, 0xEC510F05}, {0xECBF5E02, 0xECBE5E02}, {0xF7D1F06F, 0xF7D1F06E},
        {0xE151F000, 0xE1510000}, {0xE1A1F000, 0xE1A0F000}, {0xE1021F53, 0xE1021053}, {0xE19101B2, 0xE19100B2}, {0xE0001291, 0xE0000291}, {0xE12FF011, 0xE12FFF11},     // fields that must be 0 or 1
    };
    for (const auto& w : words) {
        const Instr no = arm(w.no, Isa::V5TE), yes = arm(w.yes, Isa::V5TE);
        if (no.op != Op::Undefined || yes.op == Op::Undefined) std::printf("  %08X %s, %08X %s\n", w.no, a32::format(no).c_str(), w.yes, a32::format(yes).c_str());
        CHECK(no.op == Op::Undefined && no.rd < 0 && no.rn < 0 && no.target == a32::kUnknown && no.raw == w.no && no.cond == a32::kAlways);
        CHECK(yes.op != Op::Undefined && !yes.why);
    }
    CHECK(thumb(0xC800).why && thumb(0xB400).why && thumb(0xBC00).why && thumb(0x44FF).why && thumb(0x4587).why && thumb(0x47F8, 0, Isa::V5TE).why);
    CHECK(thumb(0x4778, 0, Isa::V4T, 0x1000).op == Op::Bx && thumb(0x4778, 0, Isa::V4T, 0x1002).why);        // bx pc
    CHECK(thumb(0xDE00).op == Op::Undefined && !thumb(0xDE00).why);
    CHECK(arm(0xEE190F11).why && !arm(0xE7F000F0).why && !arm(0xE16F0F11).why);         // a reason of ours, and words that the ARM7 has nothing for
}
// What the manual leaves open and all these processors do the same way (README.md in the decoder's folder says who needs it).
TEST_CASE(allowances) {
    for (const uint32_t w : {0xE5B00004u, 0xE4900004u, 0xE5A00004u, 0xE1F000B4u, 0xE0D000B4u, 0xE7B00000u, 0xE8B10006u, 0xE8A2000Fu, 0xE8F16FFFu, 0xE8E16FFFu, 0xE0000190u, 0xE0810190u,
                             0xE1010091u, 0xE08F0010u, 0xE1A0001Fu, 0xE1B0F110u}) CHECK(arm(w).op != Op::Undefined);
    CHECK(thumb(0x4608).op == Op::Mov && thumb(0x4408).op == Op::Add && thumb(0x4508).op == Op::Cmp);         // two low registers in the form for the high ones
    CHECK(arm(0xE320F000).op == Op::Nop && arm(0xE320F003, Isa::V5TE).op == Op::Nop);                         // msr of no field: the ARMv6K put its hints there because it does nothing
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
RUN(dsp);
RUN(coprocessors);
RUN(implicit_registers);
RUN(helpers);
RUN(refusals);
RUN(allowances);
RUN(thumb_state);
RUN(sixty_four);
TEST_MAIN_END
