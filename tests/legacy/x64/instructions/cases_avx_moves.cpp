// The VEX forms that are not lane instructions (src/legacy/x64/recomp/emit_avx_moves.cpp): moves, single elements, compares and tests that set flags,
// conversions with a general register or between widths, half floats. All 256 bits of every register are compared, to the bit: nothing here chooses between
// two NaNs.
//
// The random states seldom make two registers without a common bit, so vptest and vtestps have many cases with other registers.
#include "cases.hpp"

namespace nue::x64test {
namespace {

Operand vec(bool whole, unsigned i) { return whole ? ymm(i) : xmm(i); }
Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x20); }

// Loads and stores of `bytes`: at a multiple of 32, on the stack, and, where the processor takes them, at other addresses.
void load(Cases& c, ZydisMnemonic m, bool whole, unsigned bytes, bool aligned = false) {
    c.add(m, {vec(whole, 0), data(bytes)});
    c.add(m, {vec(whole, 13), data(bytes, 0x60)});
    if (aligned) return;
    c.add(m, {vec(whole, 5), data(bytes, 0x43)});
    c.add(m, {vec(whole, 8), data_indexed(bytes, 8)});
    c.add(m, {vec(whole, 3), on_stack(bytes)});
}
void store(Cases& c, ZydisMnemonic m, bool whole, unsigned bytes, bool aligned = false) {
    c.add(m, {data(bytes), vec(whole, 1)});
    c.add(m, {data(bytes, 0x60), vec(whole, 10)});
    if (aligned) return;
    c.add(m, {data(bytes, 0x43), vec(whole, 15)});
    c.add(m, {data_indexed(bytes, 8), vec(whole, 2)});
    c.add(m, {on_stack(bytes), vec(whole, 6)});
}
// op d, a, b between xmm registers: the destination neither source, the first, the second, both
void three(Cases& c, ZydisMnemonic m) {
    c.add(m, {xmm(0), xmm(1), xmm(2)});
    c.add(m, {xmm(7), xmm(15), xmm(9)});
    c.add(m, {xmm(3), xmm(3), xmm(4)});
    c.add(m, {xmm(13), xmm(6), xmm(13)});
    c.add(m, {xmm(12), xmm(12), xmm(12)});
    c.add(m, {xmm(10), xmm(11), xmm(11)});
}

void moves(Cases& c) {
    for (const bool whole : {false, true}) {
        const unsigned bytes = whole ? 32 : 16;
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVAPS, ZYDIS_MNEMONIC_VMOVAPD, ZYDIS_MNEMONIC_VMOVDQA, ZYDIS_MNEMONIC_VMOVUPS, ZYDIS_MNEMONIC_VMOVUPD,
                                      ZYDIS_MNEMONIC_VMOVDQU}) {
            const bool aligned = m == ZYDIS_MNEMONIC_VMOVAPS || m == ZYDIS_MNEMONIC_VMOVAPD || m == ZYDIS_MNEMONIC_VMOVDQA;
            c.add(m, {vec(whole, 0), vec(whole, 1)});
            c.add(m, {vec(whole, 12), vec(whole, 5)});
            c.add(m, {vec(whole, 4), vec(whole, 4)});  // of 128 bits this is not nothing: the upper half becomes 0
            load(c, m, whole, bytes, aligned);
            store(c, m, whole, bytes, aligned);
        }
        load(c, ZYDIS_MNEMONIC_VLDDQU, whole, bytes);
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVNTPS, ZYDIS_MNEMONIC_VMOVNTPD, ZYDIS_MNEMONIC_VMOVNTDQ}) store(c, m, whole, bytes, true);
    }
    load(c, ZYDIS_MNEMONIC_VMOVNTDQA, false, 16, true);

    // One element: from memory the rest is 0, between registers it is the first source's.
    static constexpr struct { ZydisMnemonic mnemonic; unsigned bytes; } kLow[] = {
        {ZYDIS_MNEMONIC_VMOVSS, 4}, {ZYDIS_MNEMONIC_VMOVSD, 8}, {ZYDIS_MNEMONIC_VMOVD, 4}, {ZYDIS_MNEMONIC_VMOVQ, 8}};
    for (const auto& low : kLow) {
        load(c, low.mnemonic, false, low.bytes);
        store(c, low.mnemonic, false, low.bytes);
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVSS, ZYDIS_MNEMONIC_VMOVSD, ZYDIS_MNEMONIC_VMOVHLPS, ZYDIS_MNEMONIC_VMOVLHPS}) three(c, m);
    c.add(ZYDIS_MNEMONIC_VMOVQ, {xmm(0), xmm(1)});
    c.add(ZYDIS_MNEMONIC_VMOVQ, {xmm(13), xmm(6)});
    c.add(ZYDIS_MNEMONIC_VMOVQ, {xmm(9), xmm(9)});
    for (const unsigned bits : {32u, 64u}) {
        const ZydisMnemonic m = bits == 64 ? ZYDIS_MNEMONIC_VMOVQ : ZYDIS_MNEMONIC_VMOVD;
        c.add(m, {xmm(0), gpr(bits, 1)});
        c.add(m, {xmm(12), gpr(bits, 11)});
        c.add(m, {gpr(bits, 1), xmm(0)});
        c.add(m, {gpr(bits, 14), xmm(9)});
    }
    // Half of 128 bits from memory, the other from a register.
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVHPS, ZYDIS_MNEMONIC_VMOVHPD, ZYDIS_MNEMONIC_VMOVLPS, ZYDIS_MNEMONIC_VMOVLPD}) {
        c.add(m, {xmm(0), xmm(1), data(8)});
        c.add(m, {xmm(12), xmm(12), data(8, 0x43)});
        c.add(m, {xmm(5), xmm(14), data_indexed(8, 8)});
        store(c, m, false, 8);
    }
    for (const bool whole : {false, true})
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVMSKPS, ZYDIS_MNEMONIC_VMOVMSKPD}) {
            c.add(m, {gpr(32, 0), vec(whole, 1)});     // the rest of rax becomes 0
            c.add(m, {gpr(32, 10), vec(whole, 13)});
            c.add(m, {gpr(32, 6), vec(whole, 8)});
        }
    for (const unsigned i : {0u, 5u, 9u, 15u}) c.add(ZYDIS_MNEMONIC_VPMOVMSKB, {gpr(32, i), xmm(15 - i)});
    for (unsigned i = 0; i < 16; ++i) c.add(ZYDIS_MNEMONIC_VMASKMOVDQU, {xmm(i), xmm((i + 9) % 16)});        // to rdi, which is at no particular alignment

    // Encodings that an assembler does not choose: between registers with the direction of a store, and vmovq as vmovd with a wider operand.
    c.bytes({0xC5, 0xF8, 0x29, 0xC8});                 // vmovaps xmm0, xmm1
    c.bytes({0xC5, 0xFC, 0x29, 0xC8});                 // vmovaps ymm0, ymm1
    c.bytes({0xC5, 0xFC, 0x11, 0xD3});                 // vmovups ymm3, ymm2
    c.bytes({0xC5, 0xFD, 0x29, 0xC8});                 // vmovapd ymm0, ymm1
    c.bytes({0xC5, 0xFD, 0x11, 0xC8});                 // vmovupd ymm0, ymm1
    c.bytes({0xC5, 0xFD, 0x7F, 0xC8});                 // vmovdqa ymm0, ymm1
    c.bytes({0xC5, 0xFE, 0x7F, 0xC8});                 // vmovdqu ymm0, ymm1
    c.bytes({0xC5, 0xF2, 0x11, 0xD0});                 // vmovss xmm0, xmm1, xmm2
    c.bytes({0xC5, 0xF3, 0x11, 0xD0});                 // vmovsd xmm0, xmm1, xmm2
    c.bytes({0xC5, 0xF9, 0xD6, 0xC8});                 // vmovq xmm0, xmm1
    c.bytes({0xC4, 0xE1, 0xF9, 0x6E, 0x43, 0x40});     // vmovq xmm0, [rbx+40h]
    c.bytes({0xC4, 0xE1, 0xF9, 0x7E, 0x4B, 0x40});     // vmovq [rbx+40h], xmm1
}

void flags(Cases& c) {
    static constexpr struct { ZydisMnemonic mnemonic; unsigned bytes; } kCompares[] = {
        {ZYDIS_MNEMONIC_VUCOMISS, 4}, {ZYDIS_MNEMONIC_VCOMISS, 4}, {ZYDIS_MNEMONIC_VUCOMISD, 8}, {ZYDIS_MNEMONIC_VCOMISD, 8}};
    for (const auto& compare : kCompares) {
        c.add(compare.mnemonic, {xmm(0), xmm(1)});
        c.add(compare.mnemonic, {xmm(14), xmm(6)});
        c.add(compare.mnemonic, {xmm(9), xmm(9)});
        c.add(compare.mnemonic, {xmm(3), data(compare.bytes)});
        c.add(compare.mnemonic, {xmm(12), data(compare.bytes, 0x43)});
    }
    for (const bool whole : {false, true})
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VPTEST, ZYDIS_MNEMONIC_VTESTPS, ZYDIS_MNEMONIC_VTESTPD}) {
            for (const unsigned apart : {0u, 1u, 5u, 11u})
                for (unsigned i = 0; i < 16; ++i) c.add(m, {vec(whole, i), vec(whole, (i + apart) % 16)});
            c.add(m, {vec(whole, 3), data(whole ? 32 : 16)});
            c.add(m, {vec(whole, 12), data(whole ? 32 : 16, 0x43)});
        }
}

void elements(Cases& c) {
    static constexpr struct { ZydisMnemonic extract, insert; unsigned bytes, places[6]; } kElements[] = {
        {ZYDIS_MNEMONIC_VPEXTRB, ZYDIS_MNEMONIC_VPINSRB, 1, {0, 1, 7, 8, 15, 0xF6}},
        {ZYDIS_MNEMONIC_VPEXTRW, ZYDIS_MNEMONIC_VPINSRW, 2, {0, 1, 3, 4, 7, 0xFA}},
        {ZYDIS_MNEMONIC_VPEXTRD, ZYDIS_MNEMONIC_VPINSRD, 4, {0, 1, 2, 3, 7, 0xFE}},
        {ZYDIS_MNEMONIC_VPEXTRQ, ZYDIS_MNEMONIC_VPINSRQ, 8, {0, 1, 2, 3, 8, 0xFF}}};
    for (const auto& e : kElements) {
        const unsigned width = e.bytes == 8 ? 64 : 32;
        for (const unsigned place : e.places) {
            c.add(e.extract, {gpr(width, 0), xmm(1), imm(place)});                 // the rest of rax becomes 0
            c.add(e.extract, {gpr(width, 13), xmm(12), imm(place)});
            c.add(e.extract, {data(e.bytes, 0x43), xmm(9), imm(place)});
            c.add(e.insert, {xmm(0), xmm(2), gpr(width, 1), imm(place)});
            c.add(e.insert, {xmm(12), xmm(12), gpr(width, 13), imm(place)});
            c.add(e.insert, {xmm(9), xmm(4), data(e.bytes, 0x43), imm(place)});
        }
        c.add(e.extract, {on_stack(e.bytes), xmm(3), imm(1)});
        c.add(e.insert, {xmm(3), xmm(8), on_stack(e.bytes), imm(1)});
    }
    c.bytes({0xC4, 0xE3, 0x79, 0x15, 0xC8, 0x03});     // vpextrw eax, xmm1, 3 with the encoding that can write to memory

    for (const unsigned i : {0x00u, 0x10u, 0x40u, 0x90u, 0xE0u, 0x1Eu, 0x5Du, 0x9Bu, 0xC1u, 0xFFu}) {
        c.add(ZYDIS_MNEMONIC_VINSERTPS, {xmm(0), xmm(1), xmm(2), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTPS, {xmm(13), xmm(6), xmm(13), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTPS, {xmm(10), xmm(10), xmm(10), imm(i)});
        c.add(ZYDIS_MNEMONIC_VINSERTPS, {xmm(12), xmm(3), data(4, 0x43), imm(i)});            // 4 bytes, whatever bits 6 and 7 say
    }
    for (const unsigned i : {0x00u, 0x01u, 0x02u, 0x03u, 0xFEu}) {
        c.add(ZYDIS_MNEMONIC_VEXTRACTPS, {gpr(32, 0), xmm(1), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTPS, {gpr(32, 13), xmm(12), imm(i)});
        c.add(ZYDIS_MNEMONIC_VEXTRACTPS, {data(4, 0x43), xmm(9), imm(i)});
    }
}

void conversions(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCVTSI2SS, ZYDIS_MNEMONIC_VCVTSI2SD})
        for (const unsigned bits : {32u, 64u}) {
            c.add(m, {xmm(0), xmm(1), gpr(bits, 0)});
            c.add(m, {xmm(6), xmm(6), gpr(bits, 10)});
            c.add(m, {xmm(15), xmm(3), data(bits / 8)});
            c.add(m, {xmm(9), xmm(9), data_indexed(bits / 8, 4)});
        }
    static constexpr struct { ZydisMnemonic mnemonic; unsigned bytes; } kToInteger[] = {
        {ZYDIS_MNEMONIC_VCVTSS2SI, 4}, {ZYDIS_MNEMONIC_VCVTTSS2SI, 4}, {ZYDIS_MNEMONIC_VCVTSD2SI, 8}, {ZYDIS_MNEMONIC_VCVTTSD2SI, 8}};
    for (const auto& to : kToInteger)
        for (const unsigned bits : {32u, 64u}) {       // 32 bits clear the upper half of the register
            c.add(to.mnemonic, {gpr(bits, 0), xmm(1)});
            c.add(to.mnemonic, {gpr(bits, 9), xmm(14)});
            c.add(to.mnemonic, {gpr(bits, 2), data(to.bytes)});
            c.add(to.mnemonic, {gpr(bits, 13), data_indexed(to.bytes, 4)});
        }

    // Twice the width: the source is half as long as the destination. Many registers, since few numbers are at the edges.
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCVTDQ2PD, ZYDIS_MNEMONIC_VCVTPS2PD, ZYDIS_MNEMONIC_VCVTPH2PS})
        for (const bool whole : {false, true}) {
            for (unsigned i = 0; i < 16; ++i) c.add(m, {vec(whole, i), xmm((i + 7) % 16)});
            c.add(m, {vec(whole, 4), xmm(4)});
            load(c, m, whole, whole ? 16 : 8);
        }
    // Half the width: the destination is an xmm register, whose rest becomes 0.
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCVTPD2DQ, ZYDIS_MNEMONIC_VCVTTPD2DQ, ZYDIS_MNEMONIC_VCVTPD2PS})
        for (const bool whole : {false, true}) {
            for (unsigned i = 0; i < 16; ++i) c.add(m, {xmm(i), vec(whole, (i + 7) % 16)});
            c.add(m, {xmm(4), vec(whole, 4)});
            c.add(m, {xmm(2), data(whole ? 32 : 16)});
            c.add(m, {xmm(13), data(whole ? 32 : 16, 0x43)});
        }
    // The four roundings of the immediate; from bit 2 on that of MXCSR, which is to nearest here; bits 3 to 7 mean nothing.
    for (const bool whole : {false, true})
        for (const unsigned i : {0u, 1u, 2u, 3u, 4u, 7u, 0xF9u, 0xFEu}) {
            for (unsigned n = 0; n < 16; n += 3) c.add(ZYDIS_MNEMONIC_VCVTPS2PH, {xmm(n), vec(whole, (n + 7) % 16), imm(i)});
            c.add(ZYDIS_MNEMONIC_VCVTPS2PH, {xmm(4), vec(whole, 4), imm(i)});
            c.add(ZYDIS_MNEMONIC_VCVTPS2PH, {data(whole ? 16 : 8), vec(whole, 1), imm(i)});
            c.add(ZYDIS_MNEMONIC_VCVTPS2PH, {data(whole ? 16 : 8, 0x43), vec(whole, 11), imm(i)});
        }
}

}  // namespace

void add_cases(Cases& c) {
    moves(c);
    flags(c);
    elements(c);
    conversions(c);
}

}  // namespace nue::x64test
