// The family of scalar floats, conversions and vector moves (src/legacy/x64/recomp/emit_sse_scalar.cpp).
//
// CaseOptions::float_bytes, by which a NaN is as good as another, is for the instructions that make a NaN or have two to choose from: sums, products,
// quotients, roots and the two estimates. min, max, cmp, the moves, and also the roundings and the conversions between float and double, which can only pass on
// the NaN they get, are compared to the bit.
#include "cases.hpp"

namespace nue::x64test {
namespace {

const CaseOptions kFloats{.float_bytes = 4}, kDoubles{.float_bytes = 8};

Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x18); }

// op xmm, xmm/m of `bytes`: other registers, the destination itself, memory at its own alignment and away from it.
void two_operands(Cases& c, ZydisMnemonic m, unsigned bytes, CaseOptions o = {}) {
    c.add(m, {xmm(0), xmm(1)}, o);
    c.add(m, {xmm(7), xmm(15)}, o);
    c.add(m, {xmm(14), xmm(2)}, o);
    c.add(m, {xmm(9), xmm(9)}, o);
    c.add(m, {xmm(3), data(bytes)}, o);
    c.add(m, {xmm(11), data_indexed(bytes, 4)}, o);
    c.add(m, {xmm(8), data(bytes, 0x43)}, o);
}
void two_operands(Cases& c, ZydisMnemonic m, unsigned bytes, unsigned immediate) {
    c.add(m, {xmm(0), xmm(1), imm(immediate)});
    c.add(m, {xmm(13), xmm(6), imm(immediate)});
    c.add(m, {xmm(10), xmm(10), imm(immediate)});
    c.add(m, {xmm(2), data(bytes), imm(immediate)});
    c.add(m, {xmm(12), data_indexed(bytes, 4), imm(immediate)});
}

void arithmetic(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADDSS, ZYDIS_MNEMONIC_SUBSS, ZYDIS_MNEMONIC_MULSS, ZYDIS_MNEMONIC_DIVSS, ZYDIS_MNEMONIC_SQRTSS})
        two_operands(c, m, 4, kFloats);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADDSD, ZYDIS_MNEMONIC_SUBSD, ZYDIS_MNEMONIC_MULSD, ZYDIS_MNEMONIC_DIVSD, ZYDIS_MNEMONIC_SQRTSD})
        two_operands(c, m, 8, kDoubles);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MINSS, ZYDIS_MNEMONIC_MAXSS}) two_operands(c, m, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MINSD, ZYDIS_MNEMONIC_MAXSD}) two_operands(c, m, 8);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_RCPSS, ZYDIS_MNEMONIC_RSQRTSS}) two_operands(c, m, 4, CaseOptions{.estimate = true, .float_bytes = 4});
    for (unsigned i = 0; i < 16; ++i) {                // every register, on both sides
        c.add(ZYDIS_MNEMONIC_ADDSS, {xmm(i), xmm((i + 5) % 16)}, kFloats);
        c.add(ZYDIS_MNEMONIC_MULSD, {xmm(i), xmm((i + 11) % 16)}, kDoubles);
    }
}

void compares(Cases& c) {
    for (unsigned predicate = 0; predicate < 8; ++predicate) {
        two_operands(c, ZYDIS_MNEMONIC_CMPSS, 4, predicate);
        two_operands(c, ZYDIS_MNEMONIC_CMPSD, 8, predicate);
    }
    // The bits above the third mean nothing in a legacy form: 8 + 4 is not the predicate 12 of a VEX one, nor 8 + 3 the 11.
    for (const unsigned i : {0x08u, 0x0Bu, 0x0Cu, 0x0Fu, 0x11u, 0xE5u}) {
        c.add(ZYDIS_MNEMONIC_CMPSS, {xmm(4), xmm(5), imm(i)});
        c.add(ZYDIS_MNEMONIC_CMPSD, {xmm(4), xmm(5), imm(i)});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_UCOMISS, ZYDIS_MNEMONIC_COMISS}) two_operands(c, m, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_UCOMISD, ZYDIS_MNEMONIC_COMISD}) two_operands(c, m, 8);
}

void roundings(Cases& c) {
    for (unsigned i = 0; i < 16; ++i) {
        two_operands(c, ZYDIS_MNEMONIC_ROUNDSS, 4, i);
        two_operands(c, ZYDIS_MNEMONIC_ROUNDSD, 8, i);
    }
}

void conversions(Cases& c) {
    two_operands(c, ZYDIS_MNEMONIC_CVTSS2SD, 4);
    two_operands(c, ZYDIS_MNEMONIC_CVTSD2SS, 8);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTSI2SS, ZYDIS_MNEMONIC_CVTSI2SD}) {
        for (const unsigned bits : {32u, 64u}) {
            c.add(m, {xmm(0), gpr(bits, 0)});
            c.add(m, {xmm(6), gpr(bits, 10)});
            c.add(m, {xmm(15), gpr(bits, 5)});
            c.add(m, {xmm(1), data(bits / 8)});
            c.add(m, {xmm(9), data_indexed(bits / 8, 4)});
            c.add(m, {xmm(2), on_stack(bits / 8)});
        }
    }
    const auto to_integer = [&](ZydisMnemonic m, unsigned bytes) {
        for (const unsigned bits : {32u, 64u}) {       // 32 bits clear the upper half of the register
            c.add(m, {gpr(bits, 0), xmm(1)});
            c.add(m, {gpr(bits, 9), xmm(14)});
            c.add(m, {gpr(bits, 7), xmm(7)});
            c.add(m, {gpr(bits, 2), data(bytes)});
            c.add(m, {gpr(bits, 13), data_indexed(bytes, 4)});
        }
    };
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTSS2SI, ZYDIS_MNEMONIC_CVTTSS2SI}) to_integer(m, 4);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTSD2SI, ZYDIS_MNEMONIC_CVTTSD2SI}) to_integer(m, 8);
}

// Between registers (if there is such a form), from memory and to memory.
void moves_of(Cases& c, ZydisMnemonic m, unsigned bytes, bool registers, bool aligned) {
    if (registers) for (unsigned i = 0; i < 16; ++i) c.add(m, {xmm(i), xmm((i * 7 + 3) % 16)});
    if (registers) c.add(m, {xmm(4), xmm(4)});
    c.add(m, {xmm(0), data(bytes)});
    c.add(m, {xmm(13), data(bytes, 0x60)});
    c.add(m, {data(bytes), xmm(1)});
    c.add(m, {data(bytes, 0x60), xmm(10)});
    if (aligned) return;                               // the processor stops at an address that is not a multiple of 16; the translation does not
    c.add(m, {xmm(5), data(bytes, 0x43)});
    c.add(m, {xmm(8), data_indexed(bytes, 8)});
    c.add(m, {xmm(3), on_stack(bytes)});
    c.add(m, {data(bytes, 0x43), xmm(15)});
    c.add(m, {data_indexed(bytes, 8), xmm(2)});
    c.add(m, {on_stack(bytes), xmm(6)});
}

void moves(Cases& c) {
    moves_of(c, ZYDIS_MNEMONIC_MOVSS, 4, true, false);
    moves_of(c, ZYDIS_MNEMONIC_MOVSD, 8, true, false);
    moves_of(c, ZYDIS_MNEMONIC_MOVQ, 8, true, false);
    moves_of(c, ZYDIS_MNEMONIC_MOVD, 4, false, false);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVHPS, ZYDIS_MNEMONIC_MOVLPS, ZYDIS_MNEMONIC_MOVHPD, ZYDIS_MNEMONIC_MOVLPD}) moves_of(c, m, 8, false, false);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVAPS, ZYDIS_MNEMONIC_MOVAPD, ZYDIS_MNEMONIC_MOVDQA}) moves_of(c, m, 16, true, true);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVUPS, ZYDIS_MNEMONIC_MOVUPD, ZYDIS_MNEMONIC_MOVDQU}) moves_of(c, m, 16, true, false);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVNTPS, ZYDIS_MNEMONIC_MOVNTPD, ZYDIS_MNEMONIC_MOVNTDQ}) {
        c.add(m, {data(16), xmm(1)});
        c.add(m, {data(16, 0x60), xmm(12)});
    }
    c.add(ZYDIS_MNEMONIC_MOVNTDQA, {xmm(0), data(16)});
    c.add(ZYDIS_MNEMONIC_MOVNTDQA, {xmm(11), data(16, 0x60)});
    c.add(ZYDIS_MNEMONIC_LDDQU, {xmm(0), data(16)});
    c.add(ZYDIS_MNEMONIC_LDDQU, {xmm(11), data(16, 0x43)});
    c.add(ZYDIS_MNEMONIC_LDDQU, {xmm(6), data_indexed(16, 4)});
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVHLPS, ZYDIS_MNEMONIC_MOVLHPS}) {
        c.add(m, {xmm(0), xmm(1)});
        c.add(m, {xmm(13), xmm(6)});
        c.add(m, {xmm(7), xmm(7)});
        c.add(m, {xmm(5), xmm(12)});
    }
    for (const unsigned bits : {32u, 64u}) {           // the two names of one instruction
        const ZydisMnemonic m = bits == 64 ? ZYDIS_MNEMONIC_MOVQ : ZYDIS_MNEMONIC_MOVD;
        c.add(m, {xmm(0), gpr(bits, 1)});
        c.add(m, {xmm(12), gpr(bits, 11)});
        c.add(m, {gpr(bits, 1), xmm(0)});
        c.add(m, {gpr(bits, 14), xmm(9)});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVMSKPS, ZYDIS_MNEMONIC_MOVMSKPD}) {
        c.add(m, {gpr(32, 0), xmm(1)});
        c.add(m, {gpr(32, 10), xmm(13)});
        c.add(m, {gpr(32, 6), xmm(8)});
    }
    c.bytes({0x48, 0x0F, 0x50, 0xC1});                 // movmskps rax, xmm1

    // Encodings that an assembler does not choose: between registers with the direction of a store, and movq as movd with a wider operand.
    c.bytes({0xF3, 0x0F, 0x11, 0xC8});                 // movss xmm0, xmm1
    c.bytes({0xF2, 0x0F, 0x11, 0xD3});                 // movsd xmm3, xmm2
    c.bytes({0x66, 0x0F, 0xD6, 0xC8});                 // movq xmm0, xmm1
    c.bytes({0x66, 0x44, 0x0F, 0xD6, 0xCA});           // movq xmm2, xmm9
    c.bytes({0x0F, 0x29, 0xC8});                       // movaps xmm0, xmm1
    c.bytes({0x41, 0x0F, 0x29, 0xD2});                 // movaps xmm10, xmm2
    c.bytes({0x0F, 0x11, 0xC8});                       // movups xmm0, xmm1
    c.bytes({0x66, 0x0F, 0x29, 0xC8});                 // movapd xmm0, xmm1
    c.bytes({0x66, 0x0F, 0x11, 0xC8});                 // movupd xmm0, xmm1
    c.bytes({0x66, 0x0F, 0x7F, 0xC8});                 // movdqa xmm0, xmm1
    c.bytes({0xF3, 0x0F, 0x7F, 0xC8});                 // movdqu xmm0, xmm1
    c.bytes({0x66, 0x48, 0x0F, 0x6E, 0x43, 0x40});     // movq xmm0, [rbx+40h]
    c.bytes({0x66, 0x48, 0x0F, 0x7E, 0x4B, 0x40});     // movq [rbx+40h], xmm1
}

}  // namespace

void add_cases(Cases& c) {
    arithmetic(c);
    compares(c);
    roundings(c);
    conversions(c);
    moves(c);
}

}  // namespace nue::x64test
