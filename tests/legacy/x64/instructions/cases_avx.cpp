// The VEX form of every lane instruction, and what only AVX has (src/legacy/x64/recomp/emit_avx.cpp). The other VEX forms: cases_avx_moves.cpp.
//
// What the legacy forms compute has its own cases (cases_sse_*.cpp). These are about what a VEX form adds: a destination that is neither source, the first, the
// second or both; the bits above the result, which become 0; the second half of 256 bits; memory at any address, which a legacy form would refuse. Every case
// compares the 256 bits of all sixteen registers.
//
// CaseOptions::float_bytes, by which a NaN is as good as another, is for the instructions that make a NaN or have two to choose from: sums, products,
// quotients, roots and estimates. All others are compared to the bit.
#include "cases.hpp"
#include "recomp/families.h"
#include "recomp/output.h"

#include <set>

namespace nue::x64test {
namespace {

const CaseOptions kBits{}, kFloats{.float_bytes = 4}, kDoubles{.float_bytes = 8}, kEstimates{.estimate = true, .float_bytes = 4};

Operand vec(bool whole, unsigned i) { return whole ? ymm(i) : xmm(i); }
// A fourth register sits in the immediate byte, and Zydis's encoder wants to be told.
Operand mask(bool whole, unsigned i) { Operand o = vec(whole, i); o.z.reg.is4 = ZYAN_TRUE; return o; }
unsigned bytes_of(bool whole) { return whole ? 32 : 16; }

// op d, a, b/m. `bytes` of memory: all of them, or what a scalar one reads.
void three(Cases& c, ZydisMnemonic m, bool whole, CaseOptions o = {}, unsigned bytes = 0) {
    if (!bytes) bytes = bytes_of(whole);
    const auto v = [&](unsigned i) { return vec(whole, i); };
    c.add(m, {v(0), v(1), v(2)}, o);
    c.add(m, {v(7), v(15), v(9)}, o);
    c.add(m, {v(3), v(3), v(4)}, o);                   // the destination is the first source, the second, both
    c.add(m, {v(13), v(6), v(13)}, o);
    c.add(m, {v(12), v(12), v(12)}, o);
    c.add(m, {v(10), v(11), v(11)}, o);
    c.add(m, {v(2), v(8), data(bytes)}, o);
    c.add(m, {v(14), v(14), data(bytes, 0x43)}, o);
}
// op d, a, b/m, i
void three_and_immediate(Cases& c, ZydisMnemonic m, bool whole, unsigned immediate, CaseOptions o = {}, unsigned bytes = 0) {
    if (!bytes) bytes = bytes_of(whole);
    const auto v = [&](unsigned i) { return vec(whole, i); };
    c.add(m, {v(0), v(1), v(2), imm(immediate)}, o);
    c.add(m, {v(9), v(5), v(9), imm(immediate)}, o);
    c.add(m, {v(10), v(11), v(11), imm(immediate)}, o);
    c.add(m, {v(14), v(8), data(bytes, 0x43), imm(immediate)}, o);
}
// op d, s/m
void two(Cases& c, ZydisMnemonic m, bool whole, CaseOptions o = {}, unsigned bytes = 0) {
    if (!bytes) bytes = bytes_of(whole);
    const auto v = [&](unsigned i) { return vec(whole, i); };
    c.add(m, {v(0), v(1)}, o);
    c.add(m, {v(13), v(6)}, o);
    c.add(m, {v(4), v(4)}, o);
    c.add(m, {v(2), data(bytes)}, o);
    c.add(m, {v(11), data(bytes, 0x43)}, o);
}
// op d, s/m, i
void two_and_immediate(Cases& c, ZydisMnemonic m, bool whole, unsigned immediate) {
    const auto v = [&](unsigned i) { return vec(whole, i); };
    c.add(m, {v(0), v(1), imm(immediate)});
    c.add(m, {v(12), v(12), imm(immediate)});
    c.add(m, {v(9), data(bytes_of(whole), 0x43), imm(immediate)});
}

void packed_floats(Cases& c) {
    for (const bool whole : {false, true}) {
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VADDPS, ZYDIS_MNEMONIC_VSUBPS, ZYDIS_MNEMONIC_VMULPS, ZYDIS_MNEMONIC_VDIVPS, ZYDIS_MNEMONIC_VHADDPS,
                                      ZYDIS_MNEMONIC_VHSUBPS, ZYDIS_MNEMONIC_VADDSUBPS})
            three(c, m, whole, kFloats);
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VADDPD, ZYDIS_MNEMONIC_VSUBPD, ZYDIS_MNEMONIC_VMULPD, ZYDIS_MNEMONIC_VDIVPD, ZYDIS_MNEMONIC_VHADDPD,
                                      ZYDIS_MNEMONIC_VHSUBPD, ZYDIS_MNEMONIC_VADDSUBPD})
            three(c, m, whole, kDoubles);
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VANDPS, ZYDIS_MNEMONIC_VANDPD, ZYDIS_MNEMONIC_VANDNPS, ZYDIS_MNEMONIC_VANDNPD, ZYDIS_MNEMONIC_VORPS,
                                      ZYDIS_MNEMONIC_VORPD, ZYDIS_MNEMONIC_VXORPS, ZYDIS_MNEMONIC_VXORPD, ZYDIS_MNEMONIC_VMINPS, ZYDIS_MNEMONIC_VMINPD,
                                      ZYDIS_MNEMONIC_VMAXPS, ZYDIS_MNEMONIC_VMAXPD, ZYDIS_MNEMONIC_VUNPCKLPS, ZYDIS_MNEMONIC_VUNPCKHPS,
                                      ZYDIS_MNEMONIC_VUNPCKLPD, ZYDIS_MNEMONIC_VUNPCKHPD})
            three(c, m, whole);

        two(c, ZYDIS_MNEMONIC_VSQRTPS, whole, kFloats);
        two(c, ZYDIS_MNEMONIC_VSQRTPD, whole, kDoubles);
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VRCPPS, ZYDIS_MNEMONIC_VRSQRTPS}) two(c, m, whole, kEstimates);
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCVTDQ2PS, ZYDIS_MNEMONIC_VCVTPS2DQ, ZYDIS_MNEMONIC_VCVTTPS2DQ, ZYDIS_MNEMONIC_VMOVSHDUP,
                                      ZYDIS_MNEMONIC_VMOVSLDUP})
            two(c, m, whole);
        two(c, ZYDIS_MNEMONIC_VMOVDDUP, whole, kBits, whole ? 32 : 8);
        for (unsigned i = 0; i < 16; ++i) {
            two_and_immediate(c, ZYDIS_MNEMONIC_VROUNDPS, whole, i);
            two_and_immediate(c, ZYDIS_MNEMONIC_VROUNDPD, whole, i);
        }

        // The same bits for both halves, or a bit for every element of both.
        for (const unsigned i : {0x00u, 0x1Bu, 0x4Eu, 0xB1u, 0xE4u}) three_and_immediate(c, ZYDIS_MNEMONIC_VSHUFPS, whole, i);
        for (unsigned i = 0; i < 16; ++i) three_and_immediate(c, ZYDIS_MNEMONIC_VSHUFPD, whole, i);
        for (const unsigned i : {0x00u, 0x01u, 0x0Fu, 0x10u, 0x35u, 0x5Au, 0xA6u, 0xF0u, 0xFFu}) three_and_immediate(c, ZYDIS_MNEMONIC_VBLENDPS, whole, i);
        for (unsigned i = 0; i < 17; ++i) three_and_immediate(c, ZYDIS_MNEMONIC_VBLENDPD, whole, i);
        for (const unsigned i : {0xFFu, 0x71u, 0x31u, 0x5Au, 0xE7u, 0x0Fu}) three_and_immediate(c, ZYDIS_MNEMONIC_VDPPS, whole, i, kFloats);
        for (unsigned i = 0; i < 32; ++i) {            // a legacy compare has eight predicates
            three_and_immediate(c, ZYDIS_MNEMONIC_VCMPPS, whole, i);
            three_and_immediate(c, ZYDIS_MNEMONIC_VCMPPD, whole, i);
        }
        three_and_immediate(c, ZYDIS_MNEMONIC_VCMPPS, whole, 0xE1);          // bits 5 to 7 mean nothing
    }
    for (const unsigned i : {0x33u, 0x31u, 0x12u, 0x21u, 0x03u, 0x30u}) three_and_immediate(c, ZYDIS_MNEMONIC_VDPPD, false, i, kDoubles);
}

// The elements that are not computed come from the first source, whatever was in the destination.
void scalars(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VADDSS, ZYDIS_MNEMONIC_VSUBSS, ZYDIS_MNEMONIC_VMULSS, ZYDIS_MNEMONIC_VDIVSS, ZYDIS_MNEMONIC_VSQRTSS})
        three(c, m, false, kFloats, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VADDSD, ZYDIS_MNEMONIC_VSUBSD, ZYDIS_MNEMONIC_VMULSD, ZYDIS_MNEMONIC_VDIVSD, ZYDIS_MNEMONIC_VSQRTSD})
        three(c, m, false, kDoubles, 8);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VRCPSS, ZYDIS_MNEMONIC_VRSQRTSS}) three(c, m, false, kEstimates, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMINSS, ZYDIS_MNEMONIC_VMAXSS, ZYDIS_MNEMONIC_VCVTSS2SD}) three(c, m, false, kBits, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMINSD, ZYDIS_MNEMONIC_VMAXSD, ZYDIS_MNEMONIC_VCVTSD2SS}) three(c, m, false, kBits, 8);
    for (unsigned i = 0; i < 16; ++i) {
        three_and_immediate(c, ZYDIS_MNEMONIC_VROUNDSS, false, i, kBits, 4);
        three_and_immediate(c, ZYDIS_MNEMONIC_VROUNDSD, false, i, kBits, 8);
    }
    for (unsigned i = 0; i < 32; ++i) {
        three_and_immediate(c, ZYDIS_MNEMONIC_VCMPSS, false, i, kBits, 4);
        three_and_immediate(c, ZYDIS_MNEMONIC_VCMPSD, false, i, kBits, 8);
    }
    // The length bit of the prefix means nothing in a scalar form: vaddss xmm0, xmm1, xmm2 and vmulsd xmm3, xmm1, xmm2 with the bit that says 256.
    c.bytes({0xC5, 0xF6, 0x58, 0xC2}, kFloats);
    c.bytes({0xC5, 0xF7, 0x59, 0xDA}, kDoubles);
}

// Of 128 bits only: those of 256 are AVX2.
void packed_integers(Cases& c) {
    for (const ZydisMnemonic m : {
             ZYDIS_MNEMONIC_VPAND, ZYDIS_MNEMONIC_VPANDN, ZYDIS_MNEMONIC_VPOR, ZYDIS_MNEMONIC_VPXOR,
             ZYDIS_MNEMONIC_VPADDB, ZYDIS_MNEMONIC_VPADDW, ZYDIS_MNEMONIC_VPADDD, ZYDIS_MNEMONIC_VPADDQ,
             ZYDIS_MNEMONIC_VPSUBB, ZYDIS_MNEMONIC_VPSUBW, ZYDIS_MNEMONIC_VPSUBD, ZYDIS_MNEMONIC_VPSUBQ,
             ZYDIS_MNEMONIC_VPADDSB, ZYDIS_MNEMONIC_VPADDSW, ZYDIS_MNEMONIC_VPADDUSB, ZYDIS_MNEMONIC_VPADDUSW,
             ZYDIS_MNEMONIC_VPSUBSB, ZYDIS_MNEMONIC_VPSUBSW, ZYDIS_MNEMONIC_VPSUBUSB, ZYDIS_MNEMONIC_VPSUBUSW,
             ZYDIS_MNEMONIC_VPHADDW, ZYDIS_MNEMONIC_VPHADDD, ZYDIS_MNEMONIC_VPHADDSW, ZYDIS_MNEMONIC_VPHSUBW, ZYDIS_MNEMONIC_VPHSUBD, ZYDIS_MNEMONIC_VPHSUBSW,
             ZYDIS_MNEMONIC_VPAVGB, ZYDIS_MNEMONIC_VPAVGW, ZYDIS_MNEMONIC_VPSADBW, ZYDIS_MNEMONIC_VPSIGNB, ZYDIS_MNEMONIC_VPSIGNW, ZYDIS_MNEMONIC_VPSIGND,
             ZYDIS_MNEMONIC_VPMULLW, ZYDIS_MNEMONIC_VPMULLD, ZYDIS_MNEMONIC_VPMULHW, ZYDIS_MNEMONIC_VPMULHUW, ZYDIS_MNEMONIC_VPMULHRSW,
             ZYDIS_MNEMONIC_VPMULUDQ, ZYDIS_MNEMONIC_VPMULDQ, ZYDIS_MNEMONIC_VPMADDWD, ZYDIS_MNEMONIC_VPMADDUBSW,
             ZYDIS_MNEMONIC_VPCMPEQB, ZYDIS_MNEMONIC_VPCMPEQW, ZYDIS_MNEMONIC_VPCMPEQD, ZYDIS_MNEMONIC_VPCMPEQQ,
             ZYDIS_MNEMONIC_VPCMPGTB, ZYDIS_MNEMONIC_VPCMPGTW, ZYDIS_MNEMONIC_VPCMPGTD, ZYDIS_MNEMONIC_VPCMPGTQ,
             ZYDIS_MNEMONIC_VPMINSB, ZYDIS_MNEMONIC_VPMINSW, ZYDIS_MNEMONIC_VPMINSD, ZYDIS_MNEMONIC_VPMINUB, ZYDIS_MNEMONIC_VPMINUW, ZYDIS_MNEMONIC_VPMINUD,
             ZYDIS_MNEMONIC_VPMAXSB, ZYDIS_MNEMONIC_VPMAXSW, ZYDIS_MNEMONIC_VPMAXSD, ZYDIS_MNEMONIC_VPMAXUB, ZYDIS_MNEMONIC_VPMAXUW, ZYDIS_MNEMONIC_VPMAXUD,
             ZYDIS_MNEMONIC_VPSHUFB,
             ZYDIS_MNEMONIC_VPUNPCKLBW, ZYDIS_MNEMONIC_VPUNPCKLWD, ZYDIS_MNEMONIC_VPUNPCKLDQ, ZYDIS_MNEMONIC_VPUNPCKLQDQ,
             ZYDIS_MNEMONIC_VPUNPCKHBW, ZYDIS_MNEMONIC_VPUNPCKHWD, ZYDIS_MNEMONIC_VPUNPCKHDQ, ZYDIS_MNEMONIC_VPUNPCKHQDQ,
             ZYDIS_MNEMONIC_VPACKSSWB, ZYDIS_MNEMONIC_VPACKSSDW, ZYDIS_MNEMONIC_VPACKUSWB, ZYDIS_MNEMONIC_VPACKUSDW,
             ZYDIS_MNEMONIC_VPSLLW, ZYDIS_MNEMONIC_VPSLLD, ZYDIS_MNEMONIC_VPSLLQ, ZYDIS_MNEMONIC_VPSRLW, ZYDIS_MNEMONIC_VPSRLD, ZYDIS_MNEMONIC_VPSRLQ,
             ZYDIS_MNEMONIC_VPSRAW, ZYDIS_MNEMONIC_VPSRAD}) {
        c.add(m, {xmm(0), xmm(1), xmm(2)});
        c.add(m, {xmm(3), xmm(3), xmm(4)});
        c.add(m, {xmm(13), xmm(6), xmm(13)});
        c.add(m, {xmm(14), xmm(8), data(16, 0x43)});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VPABSB, ZYDIS_MNEMONIC_VPABSW, ZYDIS_MNEMONIC_VPABSD, ZYDIS_MNEMONIC_VPHMINPOSUW}) two(c, m, false);
    static constexpr struct { ZydisMnemonic mnemonic; unsigned bytes; } kWidenings[] = {
        {ZYDIS_MNEMONIC_VPMOVSXBW, 8}, {ZYDIS_MNEMONIC_VPMOVSXBD, 4}, {ZYDIS_MNEMONIC_VPMOVSXBQ, 2}, {ZYDIS_MNEMONIC_VPMOVSXWD, 8},
        {ZYDIS_MNEMONIC_VPMOVSXWQ, 4}, {ZYDIS_MNEMONIC_VPMOVSXDQ, 8}, {ZYDIS_MNEMONIC_VPMOVZXBW, 8}, {ZYDIS_MNEMONIC_VPMOVZXBD, 4},
        {ZYDIS_MNEMONIC_VPMOVZXBQ, 2}, {ZYDIS_MNEMONIC_VPMOVZXWD, 8}, {ZYDIS_MNEMONIC_VPMOVZXWQ, 4}, {ZYDIS_MNEMONIC_VPMOVZXDQ, 8}};
    for (const auto& w : kWidenings) two(c, w.mnemonic, false, kBits, w.bytes);

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VPSHUFD, ZYDIS_MNEMONIC_VPSHUFLW, ZYDIS_MNEMONIC_VPSHUFHW})
        for (const unsigned i : {0x00u, 0x1Bu, 0x72u, 0xE4u}) two_and_immediate(c, m, false, i);
    for (const unsigned i : {0u, 1u, 8u, 15u, 16u, 21u, 32u}) three_and_immediate(c, ZYDIS_MNEMONIC_VPALIGNR, false, i);
    for (const unsigned i : {0x00u, 0x33u, 0x5Au, 0xF1u, 0xFFu}) three_and_immediate(c, ZYDIS_MNEMONIC_VPBLENDW, false, i);
    for (const unsigned i : {0u, 3u, 4u, 7u}) three_and_immediate(c, ZYDIS_MNEMONIC_VMPSADBW, false, i);

    // By an immediate they are other instructions than the ones above, under the same names.
    static constexpr struct { ZydisMnemonic mnemonic; int64_t counts[4]; } kShifts[] = {
        {ZYDIS_MNEMONIC_VPSLLW, {0, 5, 15, 16}}, {ZYDIS_MNEMONIC_VPSLLD, {0, 9, 31, 32}}, {ZYDIS_MNEMONIC_VPSLLQ, {0, 9, 63, 64}},
        {ZYDIS_MNEMONIC_VPSRLW, {0, 5, 15, 16}}, {ZYDIS_MNEMONIC_VPSRLD, {0, 9, 31, 32}}, {ZYDIS_MNEMONIC_VPSRLQ, {0, 9, 63, 64}},
        {ZYDIS_MNEMONIC_VPSRAW, {0, 5, 15, 255}}, {ZYDIS_MNEMONIC_VPSRAD, {0, 9, 31, 255}},
        {ZYDIS_MNEMONIC_VPSLLDQ, {0, 5, 15, 16}}, {ZYDIS_MNEMONIC_VPSRLDQ, {0, 5, 15, 16}}};
    for (const auto& s : kShifts)
        for (const int64_t count : s.counts) {
            c.add(s.mnemonic, {xmm(0), xmm(1), imm(count)});
            c.add(s.mnemonic, {xmm(12), xmm(12), imm(count)});
        }
}

void only_avx(Cases& c) {
    for (const unsigned i : {0u, 6u, 13u}) {
        for (const int64_t place : {0x40, 0x43}) {
            c.add(ZYDIS_MNEMONIC_VBROADCASTSS, {xmm(i), data(4, place)});
            c.add(ZYDIS_MNEMONIC_VBROADCASTSS, {ymm(i), data(4, place)});
            c.add(ZYDIS_MNEMONIC_VBROADCASTSD, {ymm(i), data(8, place)});
            c.add(ZYDIS_MNEMONIC_VBROADCASTF128, {ymm(i), data(16, place)});
        }
    }
    c.add(ZYDIS_MNEMONIC_VBROADCASTSS, {ymm(9), data_indexed(4, 4)});

    for (const unsigned i : {0u, 1u, 0xFEu, 0xFFu}) {  // bit 0 only
        c.add(ZYDIS_MNEMONIC_VINSERTF128, {ymm(0), ymm(1), xmm(2), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTF128, {ymm(3), ymm(3), xmm(4), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTF128, {ymm(13), ymm(6), xmm(13), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTF128, {ymm(12), ymm(12), xmm(12), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTF128, {ymm(14), ymm(8), data(16, 0x43), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTF128, {xmm(0), ymm(1), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTF128, {xmm(12), ymm(12), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTF128, {data(16), ymm(9), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTF128, {data(16, 0x43), ymm(2), imm(i)});
    }
    for (unsigned low = 0; low < 4; ++low)             // every choice for each half, with zero for the other too; bits 2 and 6 mean nothing
        for (unsigned high = 0; high < 4; ++high) three_and_immediate(c, ZYDIS_MNEMONIC_VPERM2F128, true, low | high << 4);
    for (const unsigned i : {0x08u, 0x18u, 0x80u, 0x82u, 0x88u, 0xFFu, 0x44u, 0x75u}) three_and_immediate(c, ZYDIS_MNEMONIC_VPERM2F128, true, i);

    for (const bool whole : {false, true}) {
        const auto v = [&](unsigned i) { return vec(whole, i); };
        const unsigned bytes = bytes_of(whole);
        three(c, ZYDIS_MNEMONIC_VPERMILPS, whole);
        three(c, ZYDIS_MNEMONIC_VPERMILPD, whole);
        for (const unsigned i : {0x00u, 0x1Bu, 0x39u, 0x4Eu, 0xE4u, 0xFFu}) two_and_immediate(c, ZYDIS_MNEMONIC_VPERMILPS, whole, i);
        for (unsigned i = 0; i < 17; ++i) two_and_immediate(c, ZYDIS_MNEMONIC_VPERMILPD, whole, i);

        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VBLENDVPS, ZYDIS_MNEMONIC_VBLENDVPD, ZYDIS_MNEMONIC_VPBLENDVB}) {
            if (m == ZYDIS_MNEMONIC_VPBLENDVB && whole) continue;             // AVX2
            c.add(m, {v(0), v(1), v(2), mask(whole, 3)});
            c.add(m, {v(4), v(4), v(5), mask(whole, 6)});
            c.add(m, {v(11), v(9), v(11), mask(whole, 10)});
            c.add(m, {v(13), v(14), v(15), mask(whole, 13)});     // the destination is the mask
            c.add(m, {v(7), v(8), data(bytes), mask(whole, 12)});
            c.add(m, {v(12), v(8), data(bytes, 0x43), mask(whole, 12)});
        }
        // Loads clear what the mask leaves out. A store leaves it alone, which the memory shows; that a load does not even read it, no case can show.
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMASKMOVPS, ZYDIS_MNEMONIC_VMASKMOVPD}) {
            for (const int64_t place : {0x40, 0x43}) {
                c.add(m, {v(0), v(1), data(bytes, place)});
                c.add(m, {v(12), v(12), data(bytes, place)});
                c.add(m, {data(bytes, place), v(1), v(2)});
                c.add(m, {data(bytes, place), v(13), v(13)});
            }
        }
    }
    c.bytes({0xC5, 0xF8, 0x77});                       // vzeroupper
    c.bytes({0xC5, 0xFC, 0x77});                       // vzeroall
}

// Every encoding of the sets AVX and F16C goes through the tool once: a form that it does not translate is a mistake of the family, and so is a form of AVX2
// or FMA that it does translate. The cases above are a list, and what is missing from a list does not show in it.
void every_form(Cases& c) {
    namespace tool = nue::x64recomp;
    tool::register_all_families();
    tool::Program program;
    program.image.name = "cases";
    program.image.memory.assign(16, 0);
    program.image.sections.assign(1, {"cases", 0, 16, true, false, true});
    const tool::Function function{};
    const tool::Step step{};
    tool::Decoded d;
    // The system family's (emit_system.cpp), with their legacy forms.
    static const std::set<ZydisMnemonic> kElsewhere = {ZYDIS_MNEMONIC_VLDMXCSR, ZYDIS_MNEMONIC_VSTMXCSR, ZYDIS_MNEMONIC_VPCLMULQDQ, ZYDIS_MNEMONIC_VPCMPESTRI,
                                                       ZYDIS_MNEMONIC_VPCMPESTRM, ZYDIS_MNEMONIC_VPCMPISTRI, ZYDIS_MNEMONIC_VPCMPISTRM};
    std::set<ZydisMnemonic> translated;
    std::set<std::string> wrong;
    unsigned forms = 0;
    for (unsigned map = 1; map <= 3; ++map)
        for (unsigned prefix = 0; prefix < 16; ++prefix)                     // W, L and the two bits that stand for 66, F3 and F2
            for (unsigned opcode = 0; opcode < 256; ++opcode)
                for (const unsigned second : {15u, 14u})                     // vvvv: no second operand, or xmm1
                    for (unsigned modrm = 0; modrm < 16; ++modrm) {          // eight values of reg, with [rbx] and with register 2
                        const uint8_t code[] = {0xC4, uint8_t(0xE0 | map), uint8_t((prefix & 8) << 4 | second << 3 | (prefix & 7)), uint8_t(opcode),
                                                uint8_t((modrm & 8 ? 0xC2 : 0x03) | (modrm & 7) << 3), 0x21};
                        std::memcpy(program.image.memory.data(), code, sizeof code);
                        if (!tool::decode(program.image, 0, d)) continue;
                        const ZydisISASet set = d.info.meta.isa_set;
                        const bool ours = set == ZYDIS_ISA_SET_AVX || set == ZYDIS_ISA_SET_F16C;
                        const bool later = set == ZYDIS_ISA_SET_AVX2 || set == ZYDIS_ISA_SET_AVX2GATHER || set == ZYDIS_ISA_SET_FMA;
                        if ((!ours && !later) || kElsewhere.count(d.info.mnemonic)) continue;
                        tool::Output out;
                        tool::Emit e(program, function, step, d, out);
                        const bool accepted = tool::registry().emit(e) && out.problems.empty() && !out.text.empty();
                        ++forms;
                        if (accepted) translated.insert(d.info.mnemonic);
                        if (accepted != ours) wrong.insert(tool::text_of(d) + (ours ? ": not translated" : ": translated, and it is not on the console"));
                    }
    for (const std::string& w : wrong) std::printf("%s\n", w.c_str());
    std::printf("%u encodings of AVX, F16C, AVX2 and FMA, %zu mnemonics translated, %zu mistakes\n", forms, translated.size(), wrong.size());
    c.refused += unsigned(wrong.size());
}

}  // namespace

void add_cases(Cases& c) {
    packed_floats(c);
    scalars(c);
    packed_integers(c);
    only_avx(c);
    every_form(c);
}

}  // namespace nue::x64test
