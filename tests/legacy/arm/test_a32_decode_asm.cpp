// The assembler that the guests of the 32-bit consoles are written with (a32_asm.hpp): every encoder read back by the decoder, and guests of the Nintendo DS and the Game Boy
// Advance whose words came from clang.
#include "a32/decode/compare.hpp"
#include "a32_asm.hpp"
#include "nue_test.h"

#include <functional>

using namespace decode_test;
using arm_test::A32Asm;
using arm_test::Alu;
using arm_test::At;
using arm_test::Block;
using arm_test::Long;
using arm_test::Mem;
using arm_test::Sat;
using arm_test::by;
using arm_test::imm;
using arm_test::reg;

namespace {

uint32_t word_at(const std::vector<uint8_t>& bytes, size_t at, size_t count) {
    uint32_t v = 0;
    for (size_t n = 0; n < count && at + n < bytes.size(); ++n) v |= uint32_t(bytes[at + n]) << (8 * n);
    return v;
}
struct Case { std::function<void(A32Asm&)> write; const char* text; };

void compare_arm(const std::vector<Case>& cases) {
    for (const Case& c : cases) {
        A32Asm a(0x02000000);
        c.write(a);
        const std::vector<uint8_t> bytes = a.finish();
        CHECK(same(arm_text(0x02000000, word_at(bytes, 0, 4), Isa::V5TE), c.text));
    }
}
void compare_thumb(const std::vector<Case>& cases) {
    for (const Case& c : cases) {
        A32Asm a(0x02000000);
        c.write(a);
        const std::vector<uint8_t> bytes = a.finish();
        CHECK(same(thumb_text(0x02000000, word_at(bytes, 0, 2), word_at(bytes, 2, 2), Isa::V5TE), c.text));
    }
}
void compare_words(const std::vector<uint8_t>& bytes, const std::vector<uint32_t>& words) {
    CHECK_EQ(bytes.size(), words.size() * 4);
    for (size_t n = 0; n < words.size(); ++n) {
        if (word_at(bytes, 4 * n, 4) != words[n]) std::printf("  at %03zX: %08X, clang has %08X\n", 4 * n, word_at(bytes, 4 * n, 4), words[n]);
        CHECK(word_at(bytes, 4 * n, 4) == words[n]);
    }
}
bool throws(const std::function<void(A32Asm&)>& write) {
    A32Asm a(0);
    try {
        write(a);
        a.finish();
    } catch (const std::runtime_error&) { return true; }
    return false;
}

}  // namespace

TEST_CASE(arm_encoders) {
    using namespace arm_test;
    compare_arm({
        {[](A32Asm& a) { a.dp(BIC, 1, 2, by(3, ROR, 4), true, LT); }, "bicslt r1, r2, r3, ror r4"},
        {[](A32Asm& a) { a.mov(0, imm(0x04000000)); }, "mov r0, #0x4000000"},
        {[](A32Asm& a) { a.mov(0, reg(9, LSR, 24)); }, "lsr r0, r9, #24"},
        {[](A32Asm& a) { a.add(0, 1, imm(2)); }, "add r0, r1, #2"},
        {[](A32Asm& a) { a.sub(13, 13, imm(8)); }, "sub sp, sp, #8"},
        {[](A32Asm& a) { a.subs(3, 3, imm(1)); }, "subs r3, r3, #1"},
        {[](A32Asm& a) { a.orr(0, 0, reg(1)); }, "orr r0, r0, r1"},
        {[](A32Asm& a) { a.and_(1, 1, imm(15)); }, "and r1, r1, #0xF"},
        {[](A32Asm& a) { a.cmp(1, reg(2)); }, "cmp r1, r2"},
        {[](A32Asm& a) { a.tst(1, imm(0x100)); }, "tst r1, #0x100"},
        {[](A32Asm& a) { a.nop(); }, "mov r0, r0"},
        {[](A32Asm& a) { a.adr(0, "x", 1); a.word(0); a.word(0); a.label("x"); }, "add r0, pc, #5 ; 0x0200000D"},
        {[](A32Asm& a) { a.label("x"); a.adr(0, "x"); }, "sub r0, pc, #8 ; 0x02000000"},
        {[](A32Asm& a) { a.b("x", NE); a.word(0); a.label("x"); }, "bne 0x02000008"},
        {[](A32Asm& a) { a.label("x"); a.bl("x"); }, "bl 0x02000000"},
        {[](A32Asm& a) { a.blx("x"); a.half(0); a.label("x"); }, "blx 0x02000006"},
        {[](A32Asm& a) { a.bx(14); }, "bx lr"},
        {[](A32Asm& a) { a.blx_reg(3, EQ); }, "blxeq r3"},
        {[](A32Asm& a) { a.ldr_lit(1, "x"); a.word(0); a.label("x"); }, "ldr r1, [pc] ; 0x02000008"},
        {[](A32Asm& a) { a.label("x"); a.ldr_lit(1, "x"); }, "ldr r1, [pc, #-8] ; 0x02000000"},
        {[](A32Asm& a) { a.ldr_value(2, 0x001F001F); a.nop(); }, "ldr r2, [pc] ; 0x02000008"},
        {[](A32Asm& a) { a.ldr(1, 0, 4); }, "ldr r1, [r0, #4]"},
        {[](A32Asm& a) { a.str(1, 0, 0x304); }, "str r1, [r0, #0x304]"},
        {[](A32Asm& a) { a.ldrb(1, 0, 4); }, "ldrb r1, [r0, #4]"},
        {[](A32Asm& a) { a.strb(1, 0, 4); }, "strb r1, [r0, #4]"},
        {[](A32Asm& a) { a.ldrh(1, 0, 0x34); }, "ldrh r1, [r0, #0x34]"},
        {[](A32Asm& a) { a.strh(1, 0, 0x34); }, "strh r1, [r0, #0x34]"},
        {[](A32Asm& a) { a.mem(Mem::LDR, 0, 1, 4, At::Post); }, "ldr r0, [r1], #4"},
        {[](A32Asm& a) { a.mem(Mem::STR, 1, 7, 4, At::Post, NE); }, "strne r1, [r7], #4"},
        {[](A32Asm& a) { a.mem(Mem::LDRB, 0, 1, -1, At::Pre); }, "ldrb r0, [r1, #-1]!"},
        {[](A32Asm& a) { a.mem(Mem::STRB, 0, 6, 1, At::Post); }, "strb r0, [r6], #1"},
        {[](A32Asm& a) { a.mem(Mem::LDRH, 3, 0, -8); }, "ldrh r3, [r0, #-8]"},
        {[](A32Asm& a) { a.mem(Mem::STRH, 0, 6, 2, At::Post); }, "strh r0, [r6], #2"},
        {[](A32Asm& a) { a.mem(Mem::LDRSB, 0, 1, 0x7F, At::Pre); }, "ldrsb r0, [r1, #0x7F]!"},
        {[](A32Asm& a) { a.mem(Mem::LDRSH, 0, 1, 2); }, "ldrsh r0, [r1, #2]"},
        {[](A32Asm& a) { a.mem(Mem::LDRD, 2, 1, 8); }, "ldrd r2, r3, [r1, #8]"},
        {[](A32Asm& a) { a.mem(Mem::STRD, 2, 1, -8, At::Pre); }, "strd r2, r3, [r1, #-8]!"},
        {[](A32Asm& a) { a.mem(Mem::LDR, 0, 1, reg(2, LSL, 2)); }, "ldr r0, [r1, r2, lsl #2]"},
        {[](A32Asm& a) { a.mem(Mem::STRB, 0, 1, reg(2), At::Post, false, CS); }, "strbcs r0, [r1], -r2"},
        {[](A32Asm& a) { a.mem(Mem::LDRH, 0, 1, reg(2), At::Pre, false); }, "ldrh r0, [r1, -r2]!"},
        {[](A32Asm& a) { a.mem(Mem::LDRSH, 0, 15, reg(2)); }, "ldrsh r0, [pc, r2]"},
        {[](A32Asm& a) { a.push(0x4010); }, "push {r4, lr}"},
        {[](A32Asm& a) { a.pop(0x8010); }, "pop {r4, pc}"},
        {[](A32Asm& a) { a.stm(0, 0x6FF0); }, "stm r0, {r4-r11, sp, lr}"},
        {[](A32Asm& a) { a.ldm(1, 0x0034, Block::DB, true); }, "ldmdb r1!, {r2, r4, r5}"},
        {[](A32Asm& a) { a.ldm(13, 0x800F, Block::IA, true, true); }, "ldm sp!, {r0-r3, pc}^"},
        {[](A32Asm& a) { a.stm(0, 0x7FFF, Block::IB, false, true, NE); }, "stmibne r0, {r0-r12, sp, lr}^"},
        {[](A32Asm& a) { a.ldm(2, 0x0003, Block::DA); }, "ldmda r2, {r0, r1}"},
        {[](A32Asm& a) { a.mul(0, 1, 2); }, "mul r0, r1, r2"},
        {[](A32Asm& a) { a.mla(0, 1, 2, 3, true); }, "mlas r0, r1, r2, r3"},
        {[](A32Asm& a) { a.mull(Long::UMULL, 0, 1, 2, 3); }, "umull r0, r1, r2, r3"},
        {[](A32Asm& a) { a.mull(Long::UMLAL, 0, 1, 2, 3); }, "umlal r0, r1, r2, r3"},
        {[](A32Asm& a) { a.mull(Long::SMULL, 0, 1, 2, 3); }, "smull r0, r1, r2, r3"},
        {[](A32Asm& a) { a.mull(Long::SMLAL, 0, 1, 2, 3, true); }, "smlals r0, r1, r2, r3"},
        {[](A32Asm& a) { a.swp(0, 1, 2); }, "swp r0, r1, [r2]"},
        {[](A32Asm& a) { a.swp(0, 1, 2, true); }, "swpb r0, r1, [r2]"},
        {[](A32Asm& a) { a.svc(0x50000); }, "svc #0x50000"},
        {[](A32Asm& a) { a.mrs(0); }, "mrs r0, cpsr"},
        {[](A32Asm& a) { a.mrs(0, true); }, "mrs r0, spsr"},
        {[](A32Asm& a) { a.msr_control(0x1F); }, "msr cpsr_c, #0x1F"},
        {[](A32Asm& a) { a.msr(9, 3); }, "msr cpsr_fc, r3"},
        {[](A32Asm& a) { a.msr(15, 3, true); }, "msr spsr_fsxc, r3"},
        {[](A32Asm& a) { a.msr(8, imm(0xF0000000)); }, "msr cpsr_f, #0xF0000000"},
        {[](A32Asm& a) { a.mrc(0, 15, 0, 9, 1, 0); }, "mrc p15, 0, r0, c9, c1, 0"},
        {[](A32Asm& a) { a.mcr(0, 15, 0, 7, 0, 4); }, "mcr p15, 0, r0, c7, c0, 4"},
        {[](A32Asm& a) { a.mcrr(0, 1, 15, 0, 5); }, "mcrr p15, 0, r0, r1, c5"},
        {[](A32Asm& a) { a.mrrc(0, 1, 15, 2, 5); }, "mrrc p15, 2, r0, r1, c5"},
        {[](A32Asm& a) { a.clz(0, 1); }, "clz r0, r1"},
        {[](A32Asm& a) { a.saturate(Sat::QADD, 0, 1, 2); }, "qadd r0, r1, r2"},
        {[](A32Asm& a) { a.saturate(Sat::QSUB, 0, 1, 2); }, "qsub r0, r1, r2"},
        {[](A32Asm& a) { a.saturate(Sat::QDADD, 0, 1, 2); }, "qdadd r0, r1, r2"},
        {[](A32Asm& a) { a.saturate(Sat::QDSUB, 0, 1, 2); }, "qdsub r0, r1, r2"},
        {[](A32Asm& a) { a.smla(true, false, 0, 1, 2, 3); }, "smlatb r0, r1, r2, r3"},
        {[](A32Asm& a) { a.smul(false, true, 0, 1, 2); }, "smulbt r0, r1, r2"},
        {[](A32Asm& a) { a.smlaw(true, 0, 1, 2, 3); }, "smlawt r0, r1, r2, r3"},
        {[](A32Asm& a) { a.smulw(false, 0, 1, 2); }, "smulwb r0, r1, r2"},
        {[](A32Asm& a) { a.smlal(true, true, 0, 1, 2, 3); }, "smlaltt r0, r1, r2, r3"},
        {[](A32Asm& a) { a.bkpt(0x1234); }, "bkpt #0x1234"},
        {[](A32Asm& a) { a.pld(1, 32); }, "pld [r1, #0x20]"},
    });
}
TEST_CASE(thumb_encoders) {
    using namespace arm_test;
    compare_thumb({
        {[](A32Asm& a) { a.t_mov(1, 5); }, "movs r1, #5"},
        {[](A32Asm& a) { a.t_cmp(1, 5); }, "cmp r1, #5"},
        {[](A32Asm& a) { a.t_add(1, 5); }, "adds r1, #5"},
        {[](A32Asm& a) { a.t_sub(1, 5); }, "subs r1, #5"},
        {[](A32Asm& a) { a.t_add3(1, 2, 3); }, "adds r1, r2, r3"},
        {[](A32Asm& a) { a.t_sub3(1, 2, 3); }, "subs r1, r2, r3"},
        {[](A32Asm& a) { a.t_add3i(0, 1, 2); }, "adds r0, r1, #2"},
        {[](A32Asm& a) { a.t_sub3i(0, 1, 2); }, "subs r0, r1, #2"},
        {[](A32Asm& a) { a.t_lsl(0, 0, 24); }, "lsls r0, r0, #24"},
        {[](A32Asm& a) { a.t_lsr(0, 1, 32); }, "lsrs r0, r1, #32"},
        {[](A32Asm& a) { a.t_asr(0, 1, 3); }, "asrs r0, r1, #3"},
        {[](A32Asm& a) { a.t_alu(Alu::AND, 0, 1); }, "ands r0, r1"},
        {[](A32Asm& a) { a.t_alu(Alu::ROR, 0, 1); }, "rors r0, r1"},
        {[](A32Asm& a) { a.t_alu(Alu::NEG, 0, 1); }, "rsbs r0, r1, #0"},
        {[](A32Asm& a) { a.t_alu(Alu::MUL, 0, 1); }, "muls r0, r1, r0"},
        {[](A32Asm& a) { a.t_alu(Alu::MVN, 0, 1); }, "mvns r0, r1"},
        {[](A32Asm& a) { a.t_add_any(13, 1); }, "add sp, r1"},
        {[](A32Asm& a) { a.t_cmp_any(1, 12); }, "cmp r1, r12"},
        {[](A32Asm& a) { a.t_mov_any(8, 14); }, "mov r8, lr"},
        {[](A32Asm& a) { a.t_ldr_lit(3, "x"); a.half(0); a.word(0); a.label("x"); }, "ldr r3, [pc, #4] ; 0x02000008"},
        {[](A32Asm& a) { a.t_ldr_value(3, 7); a.t_bx(14); }, "ldr r3, [pc] ; 0x02000004"},
        {[](A32Asm& a) { a.t_adr(3, "x"); a.half(0); a.word(0); a.label("x"); }, "add r3, pc, #4 ; 0x02000008"},
        {[](A32Asm& a) { a.t_ldr(1, 0, 4); }, "ldr r1, [r0, #4]"},
        {[](A32Asm& a) { a.t_str(1, 0, 4); }, "str r1, [r0, #4]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDR, 1, 0, 124); }, "ldr r1, [r0, #0x7C]"},
        {[](A32Asm& a) { a.t_mem(Mem::STR, 1, 0); }, "str r1, [r0]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRB, 1, 0, 31); }, "ldrb r1, [r0, #0x1F]"},
        {[](A32Asm& a) { a.t_mem(Mem::STRB, 1, 0, 1); }, "strb r1, [r0, #1]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRH, 1, 0, 62); }, "ldrh r1, [r0, #0x3E]"},
        {[](A32Asm& a) { a.t_mem(Mem::STRH, 1, 0, 2); }, "strh r1, [r0, #2]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDR, 1, 2, reg(3)); }, "ldr r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::STR, 1, 2, reg(3)); }, "str r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRB, 1, 2, reg(3)); }, "ldrb r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::STRB, 1, 2, reg(3)); }, "strb r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRH, 1, 2, reg(3)); }, "ldrh r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::STRH, 1, 2, reg(3)); }, "strh r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRSB, 1, 2, reg(3)); }, "ldrsb r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_mem(Mem::LDRSH, 1, 2, reg(3)); }, "ldrsh r1, [r2, r3]"},
        {[](A32Asm& a) { a.t_ldr_sp(1, 1020); }, "ldr r1, [sp, #0x3FC]"},
        {[](A32Asm& a) { a.t_str_sp(1, 8); }, "str r1, [sp, #8]"},
        {[](A32Asm& a) { a.t_add_from_sp(1, 8); }, "add r1, sp, #8"},
        {[](A32Asm& a) { a.t_add_sp(16); }, "add sp, #0x10"},
        {[](A32Asm& a) { a.t_add_sp(-16); }, "sub sp, #0x10"},
        {[](A32Asm& a) { a.t_push(0xF0, true); }, "push {r4-r7, lr}"},
        {[](A32Asm& a) { a.t_pop(0x01, false); }, "pop {r0}"},
        {[](A32Asm& a) { a.t_ldm(1, 0x05); }, "ldm r1!, {r0, r2}"},
        {[](A32Asm& a) { a.t_stm(1, 0x05); }, "stm r1!, {r0, r2}"},
        {[](A32Asm& a) { a.label("x"); a.t_b("x", LE); }, "ble 0x02000000"},
        {[](A32Asm& a) { a.label("x"); a.t_b("x"); }, "b 0x02000000"},
        {[](A32Asm& a) { a.label("x"); a.t_bl("x"); }, "bl 0x02000000"},
        {[](A32Asm& a) { a.t_blx("x"); a.word(0); a.word(0); a.label("x"); }, "blx 0x0200000C"},
        {[](A32Asm& a) { a.t_bx(14); }, "bx lr"},
        {[](A32Asm& a) { a.t_blx_reg(3); }, "blx r3"},
        {[](A32Asm& a) { a.t_svc(6); }, "svc #6"},
        {[](A32Asm& a) { a.t_bkpt(1); }, "bkpt #1"},
    });
    A32Asm a(0x02000000);                           // blx from an address that is no multiple of 4
    a.label("x");
    a.word(0);
    a.half(0);
    a.t_blx("x");
    const std::vector<uint8_t> bytes = a.finish();
    CHECK(same(thumb_text(0x02000006, word_at(bytes, 6, 2), word_at(bytes, 8, 2), Isa::V5TE), "blx 0x02000000"));
}
TEST_CASE(what_does_not_fit) {
    using namespace arm_test;
    CHECK(throws([](A32Asm&) { imm(0x101); }));
    CHECK(throws([](A32Asm& a) { a.mem(Mem::LDR, 0, 1, 4096); }) && throws([](A32Asm& a) { a.mem(Mem::LDRH, 0, 1, 256); }) && throws([](A32Asm& a) { a.mem(Mem::LDRH, 0, 1, reg(2, LSL, 1)); }));
    CHECK(throws([](A32Asm& a) { a.t_mem(Mem::LDR, 0, 1, 2); }) && throws([](A32Asm& a) { a.t_mem(Mem::STRH, 0, 1, 64); }) && throws([](A32Asm& a) { a.t_add_sp(-512); }));
    CHECK(throws([](A32Asm& a) { a.t_b("x", EQ); for (int n = 0; n < 129; ++n) a.half(0); a.label("x"); }) && !throws([](A32Asm& a) { a.t_b("x", EQ); for (int n = 0; n < 128; ++n) a.half(0); a.label("x"); }));
    CHECK(throws([](A32Asm& a) { a.b("nowhere"); }));
}
// Guests of the notes on the Nintendo DS, with the words that clang gave for them.
TEST_CASE(a_picture_and_a_call_into_thumb) {
    using namespace arm_test;
    A32Asm a(0x02000000);
    a.mov(12, imm(0x04000000));
    a.mov(0, imm(0x8000));
    a.orr(0, 0, imm(3));
    a.str(0, 12, 0x304);
    a.mov(0, imm(0x80));
    a.strb(0, 12, 0x240);
    a.mov(0, imm(0x20000));
    a.str(0, 12);
    a.mov(1, imm(0x06800000));
    a.ldr_value(2, 0x001F001F);
    a.mov(3, imm(0x6000));
    a.label("fill");
    a.mem(Mem::STR, 2, 1, 4, At::Post);
    a.subs(3, 3, imm(1));
    a.b("fill", NE);
    a.mov(2, imm(0x7C00));
    a.sub(1, 1, imm(0x18000));
    a.strh(2, 1);
    a.adr(0, "add", 1);
    a.mov(1, imm(40));
    a.mov(14, reg(15));
    a.bx(0);
    a.ldr_value(2, 0x02001000);
    a.str(0, 2);
    a.label("end");
    a.b("end");
    a.label("add");
    a.t_add3i(0, 1, 2);
    a.t_bx(14);
    compare_words(a.finish(), {0xE3A0C301, 0xE3A00902, 0xE3800003, 0xE58C0304, 0xE3A00080, 0xE5CC0240, 0xE3A00802, 0xE58C0000, 0xE3A0151A, 0xE59F2038, 0xE3A03A06, 0xE4812004, 0xE2533001,
                               0x1AFFFFFC, 0xE3A02B1F, 0xE2411906, 0xE1C120B0, 0xE28F0015, 0xE3A01028, 0xE1A0E00F, 0xE12FFF10, 0xE59F200C, 0xE5820000, 0xEAFFFFFE, 0x47701C88, 0x001F001F, 0x02001000});
}
TEST_CASE(an_interrupt_handler) {
    using namespace arm_test;
    A32Asm a(0x02000000);
    a.msr_control(0x1F);
    a.ldr_value(13, 0x03002F7C);
    a.mov(12, imm(0x04000000));
    a.ldr_value(1, 0x03003FFC);
    a.adr(0, "handler");
    a.str(0, 1);
    a.mov(0, imm(8));
    a.strh(0, 12, 4);
    a.mov(0, imm(1));
    a.str(0, 12, 0x210);
    a.str(0, 12, 0x208);
    a.mov(4, imm(3));
    a.label("wait");
    a.svc(0x050000);
    a.subs(4, 4, imm(1));
    a.b("wait", NE);
    a.str(4, 12, 0x208);
    a.ldr_value(2, 0x02001000);
    a.ldrh(0, 12, 6);
    a.str(0, 2, 4);
    a.label("end");
    a.b("end");
    a.label("handler");
    a.mov(3, imm(0x04000000));
    a.ldr(1, 3, 0x214);
    a.str(1, 3, 0x214);
    a.ldr_value(2, 0x03003FF8);
    a.ldr(0, 2);
    a.orr(0, 0, reg(1));
    a.str(0, 2);
    a.ldr_value(2, 0x02001000);
    a.ldr(0, 2);
    a.add(0, 0, imm(1));
    a.str(0, 2);
    a.bx(14);
    compare_words(a.finish(), {0xE321F01F, 0xE59FD074, 0xE3A0C301, 0xE59F1070, 0xE28F0038, 0xE5810000, 0xE3A00008, 0xE1CC00B4, 0xE3A00001, 0xE58C0210, 0xE58C0208, 0xE3A04003, 0xEF050000, 0xE2544001,
                               0x1AFFFFFC, 0xE58C4208, 0xE59F2040, 0xE1DC00B6, 0xE5820004, 0xEAFFFFFE, 0xE3A03301, 0xE5931214, 0xE5831214, 0xE59F2028, 0xE5920000, 0xE1800001, 0xE5820000, 0xE59F2014,
                               0xE5920000, 0xE2800001, 0xE5820000, 0xE12FFF1E, 0x03002F7C, 0x03003FFC, 0x02001000, 0x03003FF8});
}
TEST_CASE(reading_the_card) {                       // the loop of the overlay guest: conditions on transfers, addresses that move
    using namespace arm_test;
    A32Asm a(0x02000040);
    a.mov(0, imm(0x8000));
    a.strh(0, 10);
    a.mov(0, imm(0xB7));
    a.strb(0, 10, 8);
    a.mov(0, reg(9, LSR, 24));
    a.strb(0, 10, 9);
    a.mov(0, reg(9, LSR, 16));
    a.strb(0, 10, 10);
    a.mov(0, reg(9, LSR, 8));
    a.strb(0, 10, 11);
    a.strb(9, 10, 12);
    a.mov(0, imm(0));
    a.strb(0, 10, 13);
    a.strh(0, 10, 14);
    a.mov(0, imm(0xA1000000));
    a.str(0, 10, 4);
    a.mov(7, reg(8));
    a.label("again");
    a.ldr(0, 10, 4);
    a.tst(0, imm(0x800000));
    a.mem(Mem::LDR, 1, 11, 0x10, At::Offset, NE);
    a.mem(Mem::STR, 1, 7, 4, At::Post, NE);
    a.tst(0, imm(0x80000000));
    a.b("again", NE);
    a.bx(14);
    compare_words(a.finish(), {0xE3A00902, 0xE1CA00B0, 0xE3A000B7, 0xE5CA0008, 0xE1A00C29, 0xE5CA0009, 0xE1A00829, 0xE5CA000A, 0xE1A00429, 0xE5CA000B, 0xE5CA900C, 0xE3A00000, 0xE5CA000D, 0xE1CA00BE,
                               0xE3A004A1, 0xE58A0004, 0xE1A07008, 0xE59A0004, 0xE3100502, 0x159B1010, 0x14871004, 0xE3100102, 0x1AFFFFF9, 0xE12FFF1E});
}
TEST_CASE(two_contexts_and_a_copied_block) {
    using namespace arm_test;
    A32Asm a(0x02000090);
    a.mem(Mem::STRB, 0, 6, 1, At::Post);
    a.bx(14);
    a.stm(0, 0x6FF0);
    a.ldm(1, 0x6FF0);
    a.bx(14);
    a.ldm(1, 0x0034);
    a.mov(7, reg(2));
    a.label("copy");
    a.mem(Mem::LDR, 0, 3, 4, At::Post);
    a.mem(Mem::STR, 0, 2, 4, At::Post);
    a.subs(4, 4, imm(4));
    a.b("copy", NE);
    a.mov(14, reg(15));
    a.bx(7);
    a.add(0, 0, reg(0, LSL, 2));
    compare_words(a.finish(), {0xE4C60001, 0xE12FFF1E, 0xE8806FF0, 0xE8916FF0, 0xE12FFF1E, 0xE8910034, 0xE1A07002, 0xE4930004, 0xE4820004, 0xE2544004, 0x1AFFFFFB, 0xE1A0E00F, 0xE12FFF17, 0xE0800100});
}
TEST_CASE(a_handler_of_the_game_boy_advance) {
    using namespace arm_test;
    A32Asm a(0x03000000);
    a.add(1, 0, imm(0x200));
    a.mov(2, imm(1));
    a.mem(Mem::STRH, 2, 1, 2);
    a.mem(Mem::LDRH, 3, 0, -8);
    a.orr(3, 3, imm(1));
    a.mem(Mem::STRH, 3, 0, -8);
    a.bx(14);
    a.add(0, 15, imm(1));
    a.mrs(0);
    a.msr_control(0x92);
    a.push(0x4010);
    a.pop(0x8010);
    a.t_mov(3, 9);
    a.t_lsl(0, 0, 24);
    a.t_add3(0, 0, 1);
    a.t_mem(Mem::STRH, 1, 0);
    a.t_mem(Mem::LDRH, 1, 0);
    a.t_push(0, true);
    a.t_pop(0, true);
    a.label("stay");
    a.t_b("stay");
    compare_words(a.finish(), {0xE2801C02, 0xE3A02001, 0xE1C120B2, 0xE15030B8, 0xE3833001, 0xE14030B8, 0xE12FFF1E, 0xE28F0001, 0xE10F0000, 0xE321F092, 0xE92D4010, 0xE8BD8010, 0x06002309, 0x80011840, 0xB5008801,
                               0xE7FEBD00});
}

TEST_MAIN_BEGIN
RUN(arm_encoders);
RUN(thumb_encoders);
RUN(what_does_not_fit);
RUN(a_picture_and_a_call_into_thumb);
RUN(an_interrupt_handler);
RUN(reading_the_card);
RUN(two_contexts_and_a_copied_block);
RUN(a_handler_of_the_game_boy_advance);
TEST_MAIN_END
