// The guest of VFPv2: every instruction of cases.inc as a function of its own, called case_<number>, and functions as a program of the console has them.
#include "a32/vfp/line.hpp"
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program arm11vfp() {
    A32Asm a(0x00100000);
    Program p;
    p.name = "arm11vfp";
    p.isa = Isa::V6K;
    const auto begin = [&](const std::string& name) {
        a.align(4);
        a.label(name);
        p.functions.push_back({a.here(), 0, name, false});
    };
    for (size_t n = 0; n < std::size(vfp_test::kCases); ++n) {
        begin("case_" + std::to_string(n));
        a.word(vfp_test::kCases[n].word);
        a.bx(14);
    }

    // mode(r0): the new FPSCR, and the old one back
    begin("mode");
    a.word(0xEEF11A10);                             // vmrs r1, fpscr
    a.word(0xEEE10A10);                             // vmsr fpscr, r0
    a.mov(0, reg(1));
    a.bx(14);

    // third(): 1 / 3 from two literals, which the compiler of the host could work out by itself
    begin("third");
    a.word(0xED9F0A03);                             // vldr s0, [pc, #12]
    a.word(0xEDDF0A03);                             // vldr s1, [pc, #12]
    a.word(0xEE800A20);                             // vdiv.f32 s0, s0, s1
    a.word(0xEE100A10);                             // vmov r0, s0
    a.bx(14);
    a.word(0x3F800000);
    a.word(0x40400000);
    // two_thirds(r0): the same division twice, the second time with that FPSCR
    begin("two_thirds");
    a.word(0xED9F0A07);                             // vldr s0, [pc, #28]
    a.word(0xEDDF0A07);                             // vldr s1, [pc, #28]
    a.word(0xEE801A20);                             // vdiv.f32 s2, s0, s1
    a.word(0xEEE10A10);                             // vmsr fpscr, r0
    a.word(0xED9F0A03);                             // vldr s0, [pc, #12]
    a.word(0xEDDF0A03);                             // vldr s1, [pc, #12]
    a.word(0xEEC01A20);                             // vdiv.f32 s3, s0, s1
    a.word(0xEC510A11);                             // vmov r0, r1, s2, s3
    a.bx(14);
    a.word(0x3F800000);
    a.word(0x40400000);
    begin("third_double");
    a.word(0xED9F0B03);                             // vldr d0, [pc, #12]
    a.word(0xED9F1B04);                             // vldr d1, [pc, #16]
    a.word(0xEE800B01);                             // vdiv.f64 d0, d0, d1
    a.word(0xEC510B10);                             // vmov r0, r1, d0
    a.bx(14);
    a.word(0);
    a.word(0x3FF00000);
    a.word(0);
    a.word(0x40080000);

    // multiply(out, a, b): out = b * a, matrices of 4 x 4 by rows, one number after the other
    begin("multiply");
    a.push(0x4070);
    a.mov(3, imm(4));
    a.label("row");
    a.mov(4, imm(0));
    a.label("column");
    a.add(5, 1, reg(4));
    a.word(0xED950A00);                             // vldr s0, [r5]
    a.word(0xEDD20A00);                             // vldr s1, [r2]
    a.word(0xEE201A20);                             // vmul.f32 s2, s0, s1
    a.word(0xED950A04);                             // vldr s0, [r5, #16]
    a.word(0xEDD20A01);                             // vldr s1, [r2, #4]
    a.word(0xEE001A20);                             // vmla.f32 s2, s0, s1
    a.word(0xED950A08);
    a.word(0xEDD20A02);
    a.word(0xEE001A20);
    a.word(0xED950A0C);
    a.word(0xEDD20A03);
    a.word(0xEE001A20);
    a.word(0xECA01A01);                             // vstmia r0!, {s2}
    a.add(4, 4, imm(4));
    a.cmp(4, imm(16));
    a.b("column", NE);
    a.add(2, 2, imm(16));
    a.subs(3, 3, imm(1));
    a.b("row", NE);
    a.pop(0x8070);

    // multiply_vectors(out, a, b): the same with LEN 4, as the mathematics library of the console does it: rows of a in the second and third bank, two rows of the result in the fourth,
    // the numbers of b as scalars in the first
    begin("multiply_vectors");
    a.word(0xED2D8B10);                             // vpush {d8-d15}
    a.word(0xEC914A10);                             // vldmia r1, {s8-s23}
    a.word(0xEEF1CA10);                             // vmrs r12, fpscr
    a.dp(BIC, 12, 12, imm(0x00370000));
    a.orr(12, 12, imm(0x00030000));
    a.word(0xEEE1CA10);                             // vmsr fpscr, r12: LEN 4, STRIDE 1
    a.mov(3, imm(2));
    a.label("two_rows");
    a.word(0xECB20A08);                             // vldmia r2!, {s0-s7}
    a.word(0xEE24CA00);                             // vmul.f32 s24, s8, s0
    a.word(0xEE24EA02);                             // vmul.f32 s28, s8, s4
    a.word(0xEE06CA20);                             // vmla.f32 s24, s12, s1
    a.word(0xEE06EA22);                             // vmla.f32 s28, s12, s5
    a.word(0xEE08CA01);                             // vmla.f32 s24, s16, s2
    a.word(0xEE08EA03);                             // vmla.f32 s28, s16, s6
    a.word(0xEE0ACA21);                             // vmla.f32 s24, s20, s3
    a.word(0xEE0AEA23);                             // vmla.f32 s28, s20, s7
    a.word(0xECA0CA08);                             // vstmia r0!, {s24-s31}
    a.subs(3, 3, imm(1));
    a.b("two_rows", NE);
    a.dp(BIC, 12, 12, imm(0x00030000));
    a.word(0xEEE1CA10);                             // vmsr fpscr, r12
    a.word(0xECBD8B10);                             // vpop {d8-d15}
    a.bx(14);

    // normalise(v): three numbers, unless their length is 0
    begin("normalise");
    a.word(0xEC900A03);                             // vldmia r0, {s0-s2}
    a.word(0xEE601A00);                             // vmul.f32 s3, s0, s0
    a.word(0xEE401AA0);                             // vmla.f32 s3, s1, s1
    a.word(0xEE411A01);                             // vmla.f32 s3, s2, s2
    a.word(0xEEF51A40);                             // vcmp.f32 s3, #0
    a.word(0xEEF1FA10);                             // vmrs apsr_nzcv, fpscr
    a.bx(14, EQ);
    a.word(0xEEF11AE1);                             // vsqrt.f32 s3, s3
    a.word(0xED9F2A05);                             // vldr s4, [pc, #20]
    a.word(0xEEC21A21);                             // vdiv.f32 s3, s4, s3
    a.word(0xEE200A21);                             // vmul.f32 s0, s0, s3
    a.word(0xEE600AA1);                             // vmul.f32 s1, s1, s3
    a.word(0xEE211A21);                             // vmul.f32 s2, s2, s3
    a.word(0xEC800A03);                             // vstmia r0, {s0-s2}
    a.bx(14);
    a.word(0x3F800000);

    // order(a, b), order_double(a, b): one bit for each condition that holds after the comparison
    const auto conditions = [&] {
        a.word(0xEEF1FA10);                         // vmrs apsr_nzcv, fpscr
        a.mov(0, imm(0));
        for (uint32_t k = 0; k < 14; ++k) a.dp(ORR, 0, 0, imm(1u << k), false, Cond(k));
        a.bx(14);
    };
    begin("order");
    a.word(0xEC410A10);                             // vmov s0, s1, r0, r1
    a.word(0xEEB40A60);                             // vcmp.f32 s0, s1
    conditions();
    begin("order_double");
    a.word(0xEC410B10);                             // vmov d0, r0, r1
    a.word(0xEC432B11);                             // vmov d1, r2, r3
    a.word(0xEEB40BC1);                             // vcmpe.f64 d0, d1
    conditions();
    // smaller(a, b): one reader of the flags directly behind them
    begin("smaller");
    a.word(0xEC410A10);
    a.word(0xEEB40AE0);                             // vcmpe.f32 s0, s1
    a.word(0xEEF1FA10);
    a.mov(0, reg(1), PL);
    a.bx(14);

    // blocks(from, to): how far both have moved in r0 and r1
    begin("blocks");
    a.mov(2, reg(0));
    a.mov(3, reg(1));
    a.word(0xED2D8B06);                             // vpush {d8-d10}
    a.word(0xECB08A04);                             // vldmia r0!, {s16-s19}
    a.word(0xECB0AB02);                             // vldmia r0!, {d10}
    a.word(0xECB00B05);                             // fldmiax r0!, {d0-d1}: a word further than it reads
    a.word(0xECA18B04);                             // vstmia r1!, {d8-d9}
    a.word(0xED21AA02);                             // vstmdb r1!, {s20-s21}
    a.word(0xED810B04);                             // vstr d0, [r1, #16]
    a.word(0xEDC11A06);                             // vstr s3, [r1, #24]
    a.word(0xED504A03);                             // vldr s9, [r0, #-12]
    a.word(0xEDC14A07);                             // vstr s9, [r1, #28]
    a.word(0xECBD8B06);                             // vpop {d8-d10}
    a.sub(0, 0, reg(2));
    a.sub(1, 1, reg(3));
    a.bx(14);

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
    if (save(arm11vfp(), std::filesystem::path(argv[1]) / "arm11vfp", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
