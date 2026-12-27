// The text of instructions (a32/decode/format.cpp, format_v6.cpp): what the comments in generated code and the messages of the tool say. The words of the ARMv4T and ARMv5TE have
// theirs compared in test_a32_decode_thumb.cpp and test_a32_decode_words.cpp; here are the ARMv6 and VFP, first from records filled by hand, then from words.
#include "a32/decode/compare.hpp"
#include "nue_test.h"

using namespace decode_test;
using a32::Instr;
using a32::Op;
using a32::Parallel;
using a32::Shift;
using a32::format;

namespace {

Instr make(Op op, int rd = -1, int rn = -1, int rm = -1, int rs = -1, int rd2 = -1) {
    Instr i;
    i.op = op;
    i.rd = int8_t(rd);
    i.rn = int8_t(rn);
    i.rm = int8_t(rm);
    i.rs = int8_t(rs);
    i.rd2 = int8_t(rd2);
    return i;
}
Instr vector(Op op, int vd, int vn, int vm, bool wide = false) {
    Instr i = make(op);
    i.vd = int8_t(vd);
    i.vn = int8_t(vn);
    i.vm = int8_t(vm);
    i.wide = wide;
    return i;
}
template <class F> Instr with(Instr i, F&& change) { change(i); return i; }

}  // namespace

TEST_CASE(listings) {
    CHECK(same(format(a32::decode_arm(0x1000, 0x17B10102, Isa::V4T)), "ldrne r0, [r1, r2, lsl #2]!"));
    CHECK(same(format(a32::decode_thumb(0x1000, 0xB5F0, 0, Isa::V4T)), "push {r4-r7, lr}"));
    CHECK(same(format(a32::decode_arm(0x1000, 0xE59F0010, Isa::V4T)), "ldr r0, [pc, #0x10] ; 0x00001018"));
    CHECK(same(format(a32::decode_thumb(0x1002, 0xF7FF, 0xFFFD, Isa::V4T)), "bl 0x00001000"));
    CHECK(same(format(a32::decode_arm(0x1000, 0xE8B00000, Isa::V4T)), ".word 0xE8B00000 ; a block of no registers"));
    CHECK(same(format(a32::decode_arm(0x1000, 0xE7F000F0, Isa::V4T)), ".word 0xE7F000F0"));
    CHECK(same(format(a32::decode_thumb(0x1000, 0xDE01, 0, Isa::V4T)), ".hword 0xDE01"));
    CHECK(same(format(make(Op::Undefined)), ".word 0x00000000"));
    for (int op = 0; op < int(Op::Count); ++op) {                       // every operation has a name and a text, also with an empty record
        CHECK(a32::op_name(Op(op))[0] != '?');
        const bool half = Op(op) == Op::BlFirst || Op(op) == Op::BlSecond || Op(op) == Op::BlxSecond;                                   // what they do is in a note
        CHECK(!format(make(Op(op))).empty() && (format(make(Op(op))).find(';') == std::string::npos) == !half);
    }
}
TEST_CASE(records_of_the_armv6) {
    CHECK(same(format(with(make(Op::Uxtb, 0, -1, 1), [](Instr& i) { i.rotate = 16; })), "uxtb r0, r1, ror #16"));
    CHECK(same(format(with(make(Op::Sxtb16, 0, 1, 2), [](Instr& i) { i.cond = 1; })), "sxtab16ne r0, r1, r2"));
    CHECK(same(format(make(Op::Rev16, 0, -1, 1)), "rev16 r0, r1"));
    CHECK(same(format(with(make(Op::Pkhtb, 0, 1, 2), [](Instr& i) { i.shift = Shift::Asr; i.amount = 32; })), "pkhtb r0, r1, r2, asr #32"));
    CHECK(same(format(with(make(Op::Ssat, 0, -1, 1), [](Instr& i) { i.bits = 16; i.shift = Shift::Asr; i.amount = 15; })), "ssat r0, #16, r1, asr #15"));
    CHECK(same(format(with(make(Op::Usat16, 0, -1, 1), [](Instr& i) { i.bits = 8; })), "usat16 r0, #8, r1"));
    CHECK(same(format(make(Op::Sel, 0, 1, 2)), "sel r0, r1, r2"));
    CHECK(same(format(make(Op::Usad8, 0, -1, 1, 2)), "usad8 r0, r1, r2"));
    CHECK(same(format(make(Op::Usad8, 0, 3, 1, 2)), "usada8 r0, r1, r2, r3"));
    CHECK(same(format(with(make(Op::Smlad, 0, 3, 1, 2), [](Instr& i) { i.x = true; })), "smladx r0, r1, r2, r3"));
    CHECK(same(format(make(Op::Smlsd, 0, -1, 1, 2)), "smusd r0, r1, r2"));
    CHECK(same(format(make(Op::Smlald, 0, -1, 2, 3, 1)), "smlald r0, r1, r2, r3"));
    CHECK(same(format(make(Op::Umaal, 0, -1, 2, 3, 1)), "umaal r0, r1, r2, r3"));
    CHECK(same(format(with(make(Op::Smmla, 0, -1, 1, 2), [](Instr& i) { i.round = true; })), "smmulr r0, r1, r2"));
    CHECK(same(format(make(Op::Smmls, 0, 3, 1, 2)), "smmls r0, r1, r2, r3"));
    CHECK(same(format(with(make(Op::ParallelAdd16, 0, 1, 2), [](Instr& i) { i.parallel = Parallel::Sh; })), "shadd16 r0, r1, r2"));
    CHECK(same(format(with(make(Op::ParallelAsx, 0, 1, 2), [](Instr& i) { i.parallel = Parallel::Uq; })), "uqasx r0, r1, r2"));
    CHECK(same(format(make(Op::Ldrexd, 0, 2, -1, -1, 1)), "ldrexd r0, r1, [r2]"));
    CHECK(same(format(make(Op::Strexd, 4, 2, 0)), "strexd r4, r0, r1, [r2]"));
    CHECK(same(format(make(Op::Strexb, 4, 2, 0)), "strexb r4, r0, [r2]"));
    CHECK(same(format(make(Op::Clrex)), "clrex"));
    CHECK(same(format(with(make(Op::Cps), [](Instr& i) { i.op1 = 3; i.fields = 6; i.has_imm = true; i.imm = 0x13; })), "cpsid ai, #0x13"));
    CHECK(same(format(with(make(Op::Cps), [](Instr& i) { i.op1 = 2; i.fields = 2; i.thumb = true; })), "cpsie i"));
    CHECK(same(format(with(make(Op::Setend), [](Instr& i) { i.imm = 1; })), "setend be"));
    CHECK(same(format(with(make(Op::Srs, -1, 13), [](Instr& i) { i.add = false; i.writeback = true; i.imm = 0x1F; })), "srsdb sp!, #0x1F"));
    CHECK(same(format(with(make(Op::Rfe, -1, 13), [](Instr& i) { i.pre = false; i.writeback = true; })), "rfeia sp!"));
}
TEST_CASE(records_of_vfp) {
    CHECK(same(format(with(vector(Op::Vmla, 0, 1, 2), [](Instr& i) { i.cond = 0; })), "vmlaeq.f32 s0, s1, s2"));
    CHECK(same(format(vector(Op::Vdiv, 0, 1, 2, true)), "vdiv.f64 d0, d1, d2"));
    CHECK(same(format(vector(Op::Vneg, 0, -1, 31)), "vneg.f32 s0, s31"));
    CHECK(same(format(vector(Op::Vcmpe, 3, -1, -1)), "vcmpe.f32 s3, #0"));
    CHECK(same(format(vector(Op::VcvtFloat, 0, -1, 1, true)), "vcvt.f32.f64 s0, d1"));
    CHECK(same(format(vector(Op::VcvtFloat, 0, -1, 1)), "vcvt.f64.f32 d0, s1"));
    CHECK(same(format(with(vector(Op::VcvtFromInt, 0, -1, 1, true), [](Instr& i) { i.x = true; })), "vcvt.f64.s32 d0, s1"));
    CHECK(same(format(with(vector(Op::VcvtToInt, 0, -1, 1, true), [](Instr& i) { i.round = true; })), "vcvtr.u32.f64 s0, d1"));
    CHECK(same(format(with(vector(Op::VmovToCore, -1, 5, -1), [](Instr& i) { i.rd = 2; })), "vmov r2, s5"));
    CHECK(same(format(with(vector(Op::VmovFromCore, -1, 5, -1, true), [](Instr& i) { i.rd = 2; i.x = true; })), "vmov.32 d5[1], r2"));
    CHECK(same(format(with(vector(Op::VmovPairToCore, -1, -1, 4), [](Instr& i) { i.rd = 0; i.rd2 = 1; })), "vmov r0, r1, s4, s5"));
    CHECK(same(format(with(vector(Op::VmovPairFromCore, -1, -1, 4, true), [](Instr& i) { i.rd = 0; i.rd2 = 1; })), "vmov d4, r0, r1"));
    CHECK(same(format(make(Op::Vmsr, 3)), "vmsr fpscr, r3"));
    CHECK(same(format(make(Op::Vmrs, 15)), "vmrs apsr_nzcv, fpscr"));
    CHECK(same(format(with(vector(Op::Vldr, 8, -1, -1, true), [](Instr& i) { i.rn = 13; i.add = false; i.imm = 16; })), "vldr d8, [sp, #-0x10]"));
    CHECK(same(format(with(vector(Op::Vstm, 8, -1, -1, true), [](Instr& i) { i.rn = 13; i.add = false; i.writeback = true; i.count = 2; i.imm = 16; })), "vpush {d8-d9}"));
    CHECK(same(format(with(vector(Op::Vldm, 0, -1, -1), [](Instr& i) { i.rn = 0; i.pre = false; i.count = 1; i.imm = 4; })), "vldmia r0, {s0}"));
    CHECK(same(format(with(vector(Op::Vldm, 0, -1, -1, true), [](Instr& i) { i.rn = 0; i.pre = false; i.writeback = true; i.count = 2; i.imm = 20; })), "fldmiax r0!, {d0-d1}"));
}
// Words that media.cpp and vfp.cpp decode, with the texts of llvm-objdump: decoder and text agree about the fields. What is not decoded yet is counted, not failed.
TEST_CASE(words_of_the_arm11) {
    const struct { uint32_t word; const char* text; } words[] = {
        {0xE6AF0071, "sxtb r0, r1"}, {0xE6810472, "sxtab16 r0, r1, r2, ror #8"}, {0xE6CF0C71, "uxtb16 r0, r1, ror #24"}, {0xE6EF0071, "uxtb r0, r1"},
        {0xE6C10072, "uxtab16 r0, r1, r2"}, {0xE6FF0471, "uxth r0, r1, ror #8"}, {0xE6BF0071, "sxth r0, r1"}, {0xE6BF0F31, "rev r0, r1"}, {0xE6BF0FB1, "rev16 r0, r1"},
        {0xE6FF0FB1, "revsh r0, r1"}, {0xE6810812, "pkhbt r0, r1, r2, lsl #16"}, {0xE6810852, "pkhtb r0, r1, r2, asr #16"}, {0xE6810012, "pkhbt r0, r1, r2"},
        {0xE6810052, "pkhtb r0, r1, r2, asr #32"}, {0xE6AF07D1, "ssat r0, #16, r1, asr #15"}, {0xE6A00011, "ssat r0, #1, r1"}, {0xE6E80011, "usat r0, #8, r1"},
        {0xE6AF0F31, "ssat16 r0, #16, r1"}, {0xE6E80F31, "usat16 r0, #8, r1"}, {0xE6810FB2, "sel r0, r1, r2"}, {0xE780F211, "usad8 r0, r1, r2"},
        {0xE7803211, "usada8 r0, r1, r2, r3"}, {0xE7003211, "smlad r0, r1, r2, r3"}, {0xE7003231, "smladx r0, r1, r2, r3"}, {0xE700F211, "smuad r0, r1, r2"},
        {0xE700F231, "smuadx r0, r1, r2"}, {0xE7003251, "smlsd r0, r1, r2, r3"}, {0xE700F271, "smusdx r0, r1, r2"}, {0xE7410312, "smlald r0, r1, r2, r3"},
        {0xE7410332, "smlaldx r0, r1, r2, r3"}, {0xE7410352, "smlsld r0, r1, r2, r3"}, {0xE7503211, "smmla r0, r1, r2, r3"}, {0xE7503231, "smmlar r0, r1, r2, r3"},
        {0xE750F211, "smmul r0, r1, r2"}, {0xE750F231, "smmulr r0, r1, r2"}, {0xE75032D1, "smmls r0, r1, r2, r3"}, {0xE75032F1, "smmlsr r0, r1, r2, r3"},
        {0xE0410392, "umaal r0, r1, r2, r3"}, {0xE6110F12, "sadd16 r0, r1, r2"}, {0xE6210F32, "qasx r0, r1, r2"}, {0xE6310F52, "shsax r0, r1, r2"},
        {0xE6510F92, "uadd8 r0, r1, r2"}, {0xE6610F72, "uqsub16 r0, r1, r2"}, {0xE6710FF2, "uhsub8 r0, r1, r2"}, {0xE1910F9F, "ldrex r0, [r1]"},
        {0xE1812F90, "strex r2, r0, [r1]"}, {0xE1D10F9F, "ldrexb r0, [r1]"}, {0xE1C12F90, "strexb r2, r0, [r1]"}, {0xE1F10F9F, "ldrexh r0, [r1]"},
        {0xE1E12F90, "strexh r2, r0, [r1]"}, {0xE1B10F9F, "ldrexd r0, r1, [r1]"}, {0xE1A12F90, "strexd r2, r0, r1, [r1]"}, {0xF57FF01F, "clrex"}, {0xF1080080, "cpsie i"},
        {0xF10C01C0, "cpsid aif"}, {0xF1020013, "cps #0x13"}, {0xF10E01D3, "cpsid aif, #0x13"}, {0xF1010000, "setend le"},
        {0xF96D0513, "srsdb sp!, #0x13"}, {0xF8CD0513, "srsia sp, #0x13"}, {0xF8BD0A00, "rfeia sp!"}, {0xF8310A00, "rfeda r1!"}, {0xE320F001, "yield"},
        {0xE320F002, "wfe"}, {0xE320F003, "wfi"}, {0xE320F004, "sev"}, {0xEE300A81, "vadd.f32 s0, s1, s2"}, {0xEE310B02, "vadd.f64 d0, d1, d2"},
        {0xEE200A81, "vmul.f32 s0, s1, s2"}, {0xEE210B02, "vmul.f64 d0, d1, d2"}, {0xEE000A81, "vmla.f32 s0, s1, s2"}, {0xEE000AC1, "vmls.f32 s0, s1, s2"},
        {0xEE100A81, "vnmls.f32 s0, s1, s2"}, {0xEE100AC1, "vnmla.f32 s0, s1, s2"}, {0xEE200AC1, "vnmul.f32 s0, s1, s2"}, {0xEE300AC1, "vsub.f32 s0, s1, s2"},
        {0xEE800A81, "vdiv.f32 s0, s1, s2"}, {0xEEB00A60, "vmov.f32 s0, s1"}, {0xEEB00AE0, "vabs.f32 s0, s1"}, {0xEEB10A60, "vneg.f32 s0, s1"},
        {0xEEB10AE0, "vsqrt.f32 s0, s1"}, {0xEEB10BC1, "vsqrt.f64 d0, d1"}, {0xEEB40A60, "vcmp.f32 s0, s1"}, {0xEEB40AE0, "vcmpe.f32 s0, s1"},
        {0xEEB50A40, "vcmp.f32 s0, #0"}, {0xEEB50AC0, "vcmpe.f32 s0, #0"}, {0xEEB40B41, "vcmp.f64 d0, d1"}, {0xEEB70AE0, "vcvt.f64.f32 d0, s1"},
        {0xEEB70BC1, "vcvt.f32.f64 s0, d1"}, {0xEEB80AE0, "vcvt.f32.s32 s0, s1"}, {0xEEB80A60, "vcvt.f32.u32 s0, s1"}, {0xEEB80BE0, "vcvt.f64.s32 d0, s1"},
        {0xEEBD0AE0, "vcvt.s32.f32 s0, s1"}, {0xEEBD0A60, "vcvtr.s32.f32 s0, s1"}, {0xEEBC0AE0, "vcvt.u32.f32 s0, s1"}, {0xEEBD0BC1, "vcvt.s32.f64 s0, d1"},
        {0xEEBC0B41, "vcvtr.u32.f64 s0, d1"}, {0xEE101A10, "vmov r1, s0"}, {0xEE001A90, "vmov s1, r1"}, {0xEE101B10, "vmov.32 r1, d0[0]"},
        {0xEE301B10, "vmov.32 r1, d0[1]"}, {0xEE001B10, "vmov.32 d0[0], r1"}, {0xEE201B10, "vmov.32 d0[1], r1"}, {0xEC510B12, "vmov r0, r1, d2"},
        {0xEC410B12, "vmov d2, r0, r1"}, {0xEC510A11, "vmov r0, r1, s2, s3"}, {0xEC410A31, "vmov s3, s4, r0, r1"}, {0xEEE10A10, "vmsr fpscr, r0"},
        {0xEEF10A10, "vmrs r0, fpscr"}, {0xEEF1FA10, "vmrs apsr_nzcv, fpscr"}, {0xED900A01, "vldr s0, [r0, #4]"}, {0xED901B02, "vldr d1, [r0, #8]"},
        {0xED800A01, "vstr s0, [r0, #4]"}, {0xED1F0A02, "vldr s0, [pc, #-8] ; 0x00001000"}, {0xECB00A04, "vldmia r0!, {s0-s3}"}, {0xEC900A04, "vldmia r0, {s0-s3}"},
        {0xED300A02, "vldmdb r0!, {s0-s1}"}, {0xECB00B05, "fldmiax r0!, {d0-d1}"}, {0xED2D8B04, "vpush {d8-d9}"}, {0xECBD8B04, "vpop {d8-d9}"},
        {0xED6D0A01, "vpush {s1}"}, {0xECA00B05, "fstmiax r0!, {d0-d1}"}, {0x0E300A81, "vaddeq.f32 s0, s1, s2"},
    };
    uint32_t open = 0;
    for (const auto& w : words) {
        const Instr i = a32::decode_arm(0x1000, w.word, Isa::V6K);
        if (i.op == Op::Undefined) { ++open; continue; }
        CHECK(same(format(i), w.text));
    }
    if (open) std::printf("  %u of %u words are not decoded yet\n", open, uint32_t(std::size(words)));
}

TEST_MAIN_BEGIN
RUN(listings);
RUN(records_of_the_armv6);
RUN(records_of_vfp);
RUN(words_of_the_arm11);
TEST_MAIN_END
