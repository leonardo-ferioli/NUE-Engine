// Packed float and double instructions, SSE to SSE4.1 (src/legacy/x64/recomp/emit_sse_packed_float.cpp).
//
// CaseOptions::float_bytes, by which a NaN is as good as another, is for the instructions that make a NaN or have two to choose from: sums, products,
// quotients, roots and the two estimates. All others, the roundings and the conversions between float and double too, are compared to the bit.
// A source of 16 bytes in memory is at a multiple of 16: the processor stops at any other address, and the translation does not.
#include "cases.hpp"

namespace nue::x64test {
namespace {

const CaseOptions kBits{}, kFloats{.float_bytes = 4}, kDoubles{.float_bytes = 8};

Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x20); }

// op xmm, xmm/m of `bytes`: other registers, the destination itself, memory.
void two_operands(Cases& c, ZydisMnemonic m, CaseOptions o = {}, unsigned bytes = 16) {
    c.add(m, {xmm(0), xmm(1)}, o);
    c.add(m, {xmm(7), xmm(15)}, o);
    c.add(m, {xmm(14), xmm(2)}, o);
    c.add(m, {xmm(9), xmm(9)}, o);
    c.add(m, {xmm(3), data(bytes)}, o);
    c.add(m, {xmm(11), data(bytes, 0x60)}, o);
    c.add(m, {xmm(4), on_stack(bytes)}, o);
    if (bytes == 16) return;
    c.add(m, {xmm(8), data(bytes, 0x43)}, o);          // less than 16 bytes: any address
    c.add(m, {xmm(12), data_indexed(bytes, 8)}, o);
}
void with_immediate(Cases& c, ZydisMnemonic m, unsigned immediate, CaseOptions o = {}) {
    c.add(m, {xmm(0), xmm(1), imm(immediate)}, o);
    c.add(m, {xmm(13), xmm(6), imm(immediate)}, o);
    c.add(m, {xmm(10), xmm(10), imm(immediate)}, o);
    c.add(m, {xmm(2), data(16), imm(immediate)}, o);
    c.add(m, {xmm(12), data(16, 0x60), imm(immediate)}, o);
}

void logic(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ANDPS, ZYDIS_MNEMONIC_ANDPD, ZYDIS_MNEMONIC_ANDNPS, ZYDIS_MNEMONIC_ANDNPD, ZYDIS_MNEMONIC_ORPS,
                                  ZYDIS_MNEMONIC_ORPD, ZYDIS_MNEMONIC_XORPS, ZYDIS_MNEMONIC_XORPD})
        two_operands(c, m);
}

void arithmetic(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADDPS, ZYDIS_MNEMONIC_SUBPS, ZYDIS_MNEMONIC_MULPS, ZYDIS_MNEMONIC_DIVPS, ZYDIS_MNEMONIC_SQRTPS,
                                  ZYDIS_MNEMONIC_HADDPS, ZYDIS_MNEMONIC_HSUBPS, ZYDIS_MNEMONIC_ADDSUBPS})
        two_operands(c, m, kFloats);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADDPD, ZYDIS_MNEMONIC_SUBPD, ZYDIS_MNEMONIC_MULPD, ZYDIS_MNEMONIC_DIVPD, ZYDIS_MNEMONIC_SQRTPD,
                                  ZYDIS_MNEMONIC_HADDPD, ZYDIS_MNEMONIC_HSUBPD, ZYDIS_MNEMONIC_ADDSUBPD})
        two_operands(c, m, kDoubles);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_RCPPS, ZYDIS_MNEMONIC_RSQRTPS}) two_operands(c, m, CaseOptions{.estimate = true, .float_bytes = 4});
    for (unsigned i = 0; i < 16; ++i) {                // every register, on both sides
        c.add(ZYDIS_MNEMONIC_ADDPS, {xmm(i), xmm((i + 5) % 16)}, kFloats);
        c.add(ZYDIS_MNEMONIC_MULPD, {xmm(i), xmm((i + 11) % 16)}, kDoubles);
    }
    // All products, one, none; one element, all, none; and the pairs that a sum in another order would round differently.
    for (const unsigned i : {0xFFu, 0x7Fu, 0x71u, 0xF1u, 0x31u, 0x1Fu, 0x88u, 0x5Au, 0xA5u, 0xE7u, 0x0Fu, 0xF0u})
        with_immediate(c, ZYDIS_MNEMONIC_DPPS, i, kFloats);
    for (const unsigned i : {0x33u, 0x31u, 0x32u, 0x13u, 0x23u, 0x12u, 0x21u, 0x03u, 0x30u, 0xFFu, 0xCCu})
        with_immediate(c, ZYDIS_MNEMONIC_DPPD, i, kDoubles);
}

// To the bit: with a NaN on either side, and with zeros of both signs, the second operand comes out.
void compares(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MINPS, ZYDIS_MNEMONIC_MAXPS, ZYDIS_MNEMONIC_MINPD, ZYDIS_MNEMONIC_MAXPD}) {
        two_operands(c, m);
        for (unsigned i = 0; i < 4; ++i) c.add(m, {xmm(i), xmm(i + 8)});
    }
    for (unsigned predicate = 0; predicate < 8; ++predicate) {
        with_immediate(c, ZYDIS_MNEMONIC_CMPPS, predicate);
        with_immediate(c, ZYDIS_MNEMONIC_CMPPD, predicate);
    }
    // The bits above the third mean nothing in a legacy form: 8 + 4 is not the predicate 12 of a VEX one, nor 8 + 3 the 11.
    for (const unsigned i : {0x08u, 0x0Bu, 0x0Cu, 0x0Fu, 0x11u, 0xE5u}) {
        c.add(ZYDIS_MNEMONIC_CMPPS, {xmm(4), xmm(5), imm(i)});
        c.add(ZYDIS_MNEMONIC_CMPPD, {xmm(4), xmm(5), imm(i)});
    }
}

void roundings(Cases& c) {
    for (unsigned i = 0; i < 16; ++i) {
        with_immediate(c, ZYDIS_MNEMONIC_ROUNDPS, i);
        with_immediate(c, ZYDIS_MNEMONIC_ROUNDPD, i);
    }
}

void shuffles(Cases& c) {
    for (const unsigned i : {0x00u, 0x1Bu, 0x39u, 0x4Eu, 0x72u, 0x93u, 0xB1u, 0xD8u, 0xE4u, 0xFFu}) with_immediate(c, ZYDIS_MNEMONIC_SHUFPS, i);
    for (const unsigned i : {0x00u, 0x01u, 0x02u, 0x03u, 0xFDu}) with_immediate(c, ZYDIS_MNEMONIC_SHUFPD, i);       // bits 2 to 7 mean nothing
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_UNPCKLPS, ZYDIS_MNEMONIC_UNPCKHPS, ZYDIS_MNEMONIC_UNPCKLPD, ZYDIS_MNEMONIC_UNPCKHPD, ZYDIS_MNEMONIC_MOVSHDUP,
                                  ZYDIS_MNEMONIC_MOVSLDUP})
        two_operands(c, m);
    two_operands(c, ZYDIS_MNEMONIC_MOVDDUP, kBits, 8);
    for (unsigned i = 0; i < 16; ++i) with_immediate(c, ZYDIS_MNEMONIC_BLENDPS, i);
    for (unsigned i = 0; i < 4; ++i) with_immediate(c, ZYDIS_MNEMONIC_BLENDPD, i);
    with_immediate(c, ZYDIS_MNEMONIC_BLENDPS, 0xF5);   // bits above the last element mean nothing
    with_immediate(c, ZYDIS_MNEMONIC_BLENDPD, 0xFE);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BLENDVPS, ZYDIS_MNEMONIC_BLENDVPD}) {
        two_operands(c, m);                            // the first of them writes the mask itself
        c.add(m, {xmm(5), xmm(0)});
        c.add(m, {xmm(0), xmm(0)});
        c.add(m, {xmm(0), data(16)});
    }
}

void single_elements(Cases& c) {
    for (const unsigned i : {0x00u, 0x10u, 0x20u, 0x30u, 0x40u, 0x90u, 0xE0u, 0xF0u, 0x1Eu, 0x5Du, 0x67u, 0x9Bu, 0xC1u, 0x4Fu, 0xFFu}) {
        c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(0), xmm(1), imm(i)});
        c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(13), xmm(6), imm(i)});
        c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(10), xmm(10), imm(i)});
        c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(2), data(4), imm(i)});                 // 4 bytes, whatever bits 6 and 7 say
        c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(12), data(4, 0x43), imm(i)});
    }
    c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(9), data_indexed(4, 4), imm(0xE2)});
    c.add(ZYDIS_MNEMONIC_INSERTPS, {xmm(9), on_stack(4), imm(0x38)});
    for (const unsigned i : {0x00u, 0x01u, 0x02u, 0x03u, 0xFEu}) {
        c.add(ZYDIS_MNEMONIC_EXTRACTPS, {gpr(32, 0), xmm(1), imm(i)});             // the upper half of rax becomes 0
        c.add(ZYDIS_MNEMONIC_EXTRACTPS, {gpr(32, 13), xmm(12), imm(i)});
        c.add(ZYDIS_MNEMONIC_EXTRACTPS, {data(4), xmm(7), imm(i)});
        c.add(ZYDIS_MNEMONIC_EXTRACTPS, {data(4, 0x43), xmm(9), imm(i)});
        c.add(ZYDIS_MNEMONIC_EXTRACTPS, {on_stack(4), xmm(0), imm(i)});
    }
    c.add(ZYDIS_MNEMONIC_EXTRACTPS, {data_indexed(4, 8), xmm(3), imm(2)});
    c.bytes({0x66, 0x48, 0x0F, 0x3A, 0x17, 0xC8, 0x02});                           // extractps rax, xmm1, 2
}

void conversions(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTDQ2PS, ZYDIS_MNEMONIC_CVTPS2DQ, ZYDIS_MNEMONIC_CVTTPS2DQ, ZYDIS_MNEMONIC_CVTPD2DQ, ZYDIS_MNEMONIC_CVTTPD2DQ,
                                  ZYDIS_MNEMONIC_CVTPD2PS}) {
        two_operands(c, m);
        for (unsigned i = 0; i < 4; ++i) c.add(m, {xmm(i), xmm(i + 8)});           // more numbers: few of them are at the edge of what fits
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTDQ2PD, ZYDIS_MNEMONIC_CVTPS2PD}) two_operands(c, m, kBits, 8);
}

}  // namespace

void add_cases(Cases& c) {
    logic(c);
    arithmetic(c);
    compares(c);
    roundings(c);
    shuffles(c);
    single_elements(c);
    conversions(c);
}

}  // namespace nue::x64test
