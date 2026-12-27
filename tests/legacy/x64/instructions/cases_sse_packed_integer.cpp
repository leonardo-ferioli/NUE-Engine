// Packed integer instructions, SSE2 to SSE4.2 (src/legacy/x64/recomp/emit_sse_packed_integer.cpp). Every result is compared to the bit.
//
// The states are random, and a few instructions only show what they do for operands that seldom come up: a shift by a register needs a count below the width, ptest
// a result of 0, pcmpeqq two equal numbers. Those have many cases with other registers instead of a special state.
// A source of 16 bytes in memory is at a multiple of 16: the processor stops at any other address, and the translation does not.
#include "cases.hpp"

namespace nue::x64test {
namespace {

Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x20); }

// op xmm, xmm/m of `bytes`: other registers, the destination itself, memory.
void two_operands(Cases& c, ZydisMnemonic m, unsigned bytes = 16) {
    c.add(m, {xmm(0), xmm(1)});
    c.add(m, {xmm(7), xmm(15)});
    c.add(m, {xmm(14), xmm(2)});
    c.add(m, {xmm(9), xmm(9)});
    c.add(m, {xmm(3), data(bytes)});
    c.add(m, {xmm(11), on_stack(bytes)});
    if (bytes == 16) return;
    c.add(m, {xmm(8), data(bytes, 0x43)});             // less than 16 bytes: any address
    c.add(m, {xmm(12), data_indexed(bytes, 8)});
}
void with_immediate(Cases& c, ZydisMnemonic m, unsigned immediate) {
    c.add(m, {xmm(0), xmm(1), imm(immediate)});
    c.add(m, {xmm(13), xmm(6), imm(immediate)});
    c.add(m, {xmm(10), xmm(10), imm(immediate)});
    c.add(m, {xmm(2), data(16), imm(immediate)});
}
// Every register on both sides, `apart` from each other.
void many_registers(Cases& c, ZydisMnemonic m, unsigned apart) {
    for (unsigned i = 0; i < 16; ++i) c.add(m, {xmm(i), xmm((i + apart) % 16)});
}

void one_operation_per_lane(Cases& c) {
    for (const ZydisMnemonic m : {
             ZYDIS_MNEMONIC_PAND, ZYDIS_MNEMONIC_PANDN, ZYDIS_MNEMONIC_POR, ZYDIS_MNEMONIC_PXOR,
             ZYDIS_MNEMONIC_PADDB, ZYDIS_MNEMONIC_PADDW, ZYDIS_MNEMONIC_PADDD, ZYDIS_MNEMONIC_PADDQ,
             ZYDIS_MNEMONIC_PSUBB, ZYDIS_MNEMONIC_PSUBW, ZYDIS_MNEMONIC_PSUBD, ZYDIS_MNEMONIC_PSUBQ,
             ZYDIS_MNEMONIC_PADDSB, ZYDIS_MNEMONIC_PADDSW, ZYDIS_MNEMONIC_PADDUSB, ZYDIS_MNEMONIC_PADDUSW,
             ZYDIS_MNEMONIC_PSUBSB, ZYDIS_MNEMONIC_PSUBSW, ZYDIS_MNEMONIC_PSUBUSB, ZYDIS_MNEMONIC_PSUBUSW,
             ZYDIS_MNEMONIC_PHADDW, ZYDIS_MNEMONIC_PHADDD, ZYDIS_MNEMONIC_PHADDSW, ZYDIS_MNEMONIC_PHSUBW, ZYDIS_MNEMONIC_PHSUBD, ZYDIS_MNEMONIC_PHSUBSW,
             ZYDIS_MNEMONIC_PAVGB, ZYDIS_MNEMONIC_PAVGW, ZYDIS_MNEMONIC_PSADBW,
             ZYDIS_MNEMONIC_PABSB, ZYDIS_MNEMONIC_PABSW, ZYDIS_MNEMONIC_PABSD, ZYDIS_MNEMONIC_PSIGNB, ZYDIS_MNEMONIC_PSIGNW, ZYDIS_MNEMONIC_PSIGND,
             ZYDIS_MNEMONIC_PMULLW, ZYDIS_MNEMONIC_PMULLD, ZYDIS_MNEMONIC_PMULHW, ZYDIS_MNEMONIC_PMULHUW, ZYDIS_MNEMONIC_PMULHRSW,
             ZYDIS_MNEMONIC_PMULUDQ, ZYDIS_MNEMONIC_PMULDQ, ZYDIS_MNEMONIC_PMADDWD, ZYDIS_MNEMONIC_PMADDUBSW,
             ZYDIS_MNEMONIC_PCMPEQB, ZYDIS_MNEMONIC_PCMPEQW, ZYDIS_MNEMONIC_PCMPEQD, ZYDIS_MNEMONIC_PCMPEQQ,
             ZYDIS_MNEMONIC_PCMPGTB, ZYDIS_MNEMONIC_PCMPGTW, ZYDIS_MNEMONIC_PCMPGTD, ZYDIS_MNEMONIC_PCMPGTQ,
             ZYDIS_MNEMONIC_PMINSB, ZYDIS_MNEMONIC_PMINSW, ZYDIS_MNEMONIC_PMINSD, ZYDIS_MNEMONIC_PMINUB, ZYDIS_MNEMONIC_PMINUW, ZYDIS_MNEMONIC_PMINUD,
             ZYDIS_MNEMONIC_PMAXSB, ZYDIS_MNEMONIC_PMAXSW, ZYDIS_MNEMONIC_PMAXSD, ZYDIS_MNEMONIC_PMAXUB, ZYDIS_MNEMONIC_PMAXUW, ZYDIS_MNEMONIC_PMAXUD,
             ZYDIS_MNEMONIC_PHMINPOSUW, ZYDIS_MNEMONIC_PSHUFB,
             ZYDIS_MNEMONIC_PUNPCKLBW, ZYDIS_MNEMONIC_PUNPCKLWD, ZYDIS_MNEMONIC_PUNPCKLDQ, ZYDIS_MNEMONIC_PUNPCKLQDQ,
             ZYDIS_MNEMONIC_PUNPCKHBW, ZYDIS_MNEMONIC_PUNPCKHWD, ZYDIS_MNEMONIC_PUNPCKHDQ, ZYDIS_MNEMONIC_PUNPCKHQDQ,
             ZYDIS_MNEMONIC_PACKSSWB, ZYDIS_MNEMONIC_PACKSSDW, ZYDIS_MNEMONIC_PACKUSWB, ZYDIS_MNEMONIC_PACKUSDW})
        two_operands(c, m);
    many_registers(c, ZYDIS_MNEMONIC_PCMPEQQ, 3);
    many_registers(c, ZYDIS_MNEMONIC_PCMPEQQ, 7);

    static constexpr struct { ZydisMnemonic mnemonic; unsigned bytes; } kWidenings[] = {
        {ZYDIS_MNEMONIC_PMOVSXBW, 8}, {ZYDIS_MNEMONIC_PMOVSXBD, 4}, {ZYDIS_MNEMONIC_PMOVSXBQ, 2}, {ZYDIS_MNEMONIC_PMOVSXWD, 8}, {ZYDIS_MNEMONIC_PMOVSXWQ, 4},
        {ZYDIS_MNEMONIC_PMOVSXDQ, 8}, {ZYDIS_MNEMONIC_PMOVZXBW, 8}, {ZYDIS_MNEMONIC_PMOVZXBD, 4}, {ZYDIS_MNEMONIC_PMOVZXBQ, 2}, {ZYDIS_MNEMONIC_PMOVZXWD, 8},
        {ZYDIS_MNEMONIC_PMOVZXWQ, 4}, {ZYDIS_MNEMONIC_PMOVZXDQ, 8}};
    for (const auto& w : kWidenings) two_operands(c, w.mnemonic, w.bytes);
}

void shifts(Cases& c) {
    static constexpr struct { ZydisMnemonic mnemonic; int64_t width; } kShifts[] = {
        {ZYDIS_MNEMONIC_PSLLW, 16}, {ZYDIS_MNEMONIC_PSLLD, 32}, {ZYDIS_MNEMONIC_PSLLQ, 64}, {ZYDIS_MNEMONIC_PSRLW, 16}, {ZYDIS_MNEMONIC_PSRLD, 32},
        {ZYDIS_MNEMONIC_PSRLQ, 64}, {ZYDIS_MNEMONIC_PSRAW, 16}, {ZYDIS_MNEMONIC_PSRAD, 32}};
    for (const auto& s : kShifts) {
        two_operands(c, s.mnemonic);                   // the count is 64 bits wide: most of them are far too large, half of them negative if they had a sign
        many_registers(c, s.mnemonic, 5);
        many_registers(c, s.mnemonic, 11);
        for (const int64_t count : {int64_t(0), int64_t(1), s.width / 2 - 1, s.width / 2, s.width - 1, s.width, s.width + 1, int64_t(128), int64_t(255)})
            c.add(s.mnemonic, {xmm(7), imm(count)});
        c.add(s.mnemonic, {xmm(0), imm(3)});
        c.add(s.mnemonic, {xmm(14), imm(5)});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PSLLDQ, ZYDIS_MNEMONIC_PSRLDQ}) {
        for (const int64_t bytes : {0, 1, 3, 4, 7, 8, 12, 15, 16, 17, 32, 128, 255}) c.add(m, {xmm(7), imm(bytes)});
        c.add(m, {xmm(0), imm(2)});
        c.add(m, {xmm(14), imm(9)});
    }
}

void immediates(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PSHUFD, ZYDIS_MNEMONIC_PSHUFLW, ZYDIS_MNEMONIC_PSHUFHW})
        for (const unsigned i : {0x00u, 0x1Bu, 0x39u, 0x4Eu, 0x72u, 0x93u, 0xB1u, 0xD8u, 0xE4u, 0xFFu}) with_immediate(c, m, i);
    for (const unsigned i : {0u, 1u, 4u, 8u, 15u, 16u, 17u, 24u, 31u, 32u, 255u}) with_immediate(c, ZYDIS_MNEMONIC_PALIGNR, i);
    for (const unsigned i : {0x00u, 0x01u, 0x0Fu, 0x33u, 0x5Au, 0x80u, 0xAAu, 0xF0u, 0xFFu}) with_immediate(c, ZYDIS_MNEMONIC_PBLENDW, i);
    for (const unsigned i : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 0x08u, 0xFDu}) with_immediate(c, ZYDIS_MNEMONIC_MPSADBW, i);         // bits 3 to 7 mean nothing
}

// Elements to and from general registers and memory. Immediates past the last element: the bits above the ones that count are ignored.
void elements(Cases& c) {
    static constexpr struct { ZydisMnemonic extract, insert; unsigned bytes, places[6]; } kElements[] = {
        {ZYDIS_MNEMONIC_PEXTRB, ZYDIS_MNEMONIC_PINSRB, 1, {0, 1, 7, 8, 15, 0xF6}},
        {ZYDIS_MNEMONIC_PEXTRW, ZYDIS_MNEMONIC_PINSRW, 2, {0, 1, 3, 4, 7, 0xFA}},
        {ZYDIS_MNEMONIC_PEXTRD, ZYDIS_MNEMONIC_PINSRD, 4, {0, 1, 2, 3, 7, 0xFE}},
        {ZYDIS_MNEMONIC_PEXTRQ, ZYDIS_MNEMONIC_PINSRQ, 8, {0, 1, 2, 3, 8, 0xFF}}};
    for (const auto& e : kElements) {
        const unsigned width = e.bytes == 8 ? 64 : 32;
        for (const unsigned place : e.places) {
            c.add(e.extract, {gpr(width, 0), xmm(1), imm(place)});                 // the rest of rax becomes 0
            c.add(e.extract, {gpr(width, 13), xmm(12), imm(place)});
            c.add(e.extract, {data(e.bytes), xmm(7), imm(place)});
            c.add(e.extract, {data(e.bytes, 0x43), xmm(9), imm(place)});
            c.add(e.insert, {xmm(0), gpr(width, 1), imm(place)});
            c.add(e.insert, {xmm(12), gpr(width, 13), imm(place)});
            c.add(e.insert, {xmm(7), data(e.bytes), imm(place)});
            c.add(e.insert, {xmm(9), data(e.bytes, 0x43), imm(place)});
        }
        c.add(e.extract, {data_indexed(e.bytes, 8), xmm(3), imm(1)});
        c.add(e.extract, {on_stack(e.bytes), xmm(3), imm(1)});
        c.add(e.insert, {xmm(3), data_indexed(e.bytes, 8), imm(1)});
        c.add(e.insert, {xmm(3), on_stack(e.bytes), imm(1)});
    }
    c.bytes({0x66, 0x0F, 0xC5, 0xC1, 0x03});           // pextrw eax, xmm1, 3 has two encodings: this one of SSE2
    c.bytes({0x66, 0x0F, 0x3A, 0x15, 0xC8, 0x03});     // and that of SSE4.1, which can write to memory
    c.bytes({0x66, 0x48, 0x0F, 0xC5, 0xC1, 0x06});     // pextrw rax, xmm1, 6
    c.bytes({0x66, 0x48, 0x0F, 0xC4, 0xC1, 0x05});     // pinsrw xmm0, rcx, 5

    for (const unsigned i : {0u, 5u, 9u, 15u}) c.add(ZYDIS_MNEMONIC_PMOVMSKB, {gpr(32, i), xmm(15 - i)});
    c.bytes({0x66, 0x48, 0x0F, 0xD7, 0xC1});           // pmovmskb rax, xmm1
}

void with_other_operands(Cases& c) {
    two_operands(c, ZYDIS_MNEMONIC_PTEST);
    for (const unsigned apart : {1u, 5u, 11u}) many_registers(c, ZYDIS_MNEMONIC_PTEST, apart);
    two_operands(c, ZYDIS_MNEMONIC_PBLENDVB);          // the first of them writes the mask itself
    c.add(ZYDIS_MNEMONIC_PBLENDVB, {xmm(5), xmm(0)});
    c.add(ZYDIS_MNEMONIC_PBLENDVB, {xmm(0), xmm(0)});
    c.add(ZYDIS_MNEMONIC_PBLENDVB, {xmm(0), data(16)});
    many_registers(c, ZYDIS_MNEMONIC_MASKMOVDQU, 0);   // to rdi, which is at no particular alignment
    many_registers(c, ZYDIS_MNEMONIC_MASKMOVDQU, 9);
}

}  // namespace

void add_cases(Cases& c) {
    one_operation_per_lane(c);
    shifts(c);
    immediates(c);
    elements(c);
    with_other_operands(c);
}

}  // namespace nue::x64test
