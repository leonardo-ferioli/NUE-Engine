// MMX (src/legacy/x64/recomp/emit_mmx.cpp). Every result is compared to the bit, and with it the x87 unit: the exponents of the registers written, the tags and the top of the
// stack, which every instruction changes, also one that only reads a register. run_cases.cpp fills the registers as it does the vectors, and leaves the top of the stack and the
// tags anywhere: mm3 is always the same physical register, which only shows when the top is not 0.
//
// The states are random, so instructions that need rare operands (a count below the width, two equal elements) have cases with many registers.
#include "cases.hpp"
#include "recomp/families.h"
#include "recomp/output.h"

#include <algorithm>
#include <set>

namespace nue::x64test {
namespace {

Operand mm(unsigned index) { return reg(static_cast<ZydisRegister>(ZYDIS_REGISTER_MM0 + index)); }
Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x20); }

// op mm, mm/m of `bytes`: other registers, the destination itself, memory at any address.
void two_operands(Cases& c, ZydisMnemonic m, unsigned bytes = 8) {
    c.add(m, {mm(0), mm(1)});
    c.add(m, {mm(7), mm(2)});
    c.add(m, {mm(3), mm(6)});
    c.add(m, {mm(5), mm(5)});
    c.add(m, {mm(4), data(bytes)});
    c.add(m, {mm(1), data(bytes, 0x43)});
    c.add(m, {mm(6), data_indexed(bytes, 8)});
    c.add(m, {mm(2), on_stack(bytes)});
}
void with_immediate(Cases& c, ZydisMnemonic m, unsigned immediate) {
    c.add(m, {mm(0), mm(1), imm(immediate)});
    c.add(m, {mm(6), mm(3), imm(immediate)});
    c.add(m, {mm(5), mm(5), imm(immediate)});
    c.add(m, {mm(2), data(8), imm(immediate)});
}
// Every register on both sides, `apart` from each other.
void many_registers(Cases& c, ZydisMnemonic m, unsigned apart) {
    for (unsigned i = 0; i < 8; ++i) c.add(m, {mm(i), mm((i + apart) % 8)});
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
             ZYDIS_MNEMONIC_PMULLW, ZYDIS_MNEMONIC_PMULHW, ZYDIS_MNEMONIC_PMULHUW, ZYDIS_MNEMONIC_PMULHRSW, ZYDIS_MNEMONIC_PMULUDQ, ZYDIS_MNEMONIC_PMADDWD, ZYDIS_MNEMONIC_PMADDUBSW,
             ZYDIS_MNEMONIC_PCMPEQB, ZYDIS_MNEMONIC_PCMPEQW, ZYDIS_MNEMONIC_PCMPEQD, ZYDIS_MNEMONIC_PCMPGTB, ZYDIS_MNEMONIC_PCMPGTW, ZYDIS_MNEMONIC_PCMPGTD,
             ZYDIS_MNEMONIC_PMINUB, ZYDIS_MNEMONIC_PMINSW, ZYDIS_MNEMONIC_PMAXUB, ZYDIS_MNEMONIC_PMAXSW,
             ZYDIS_MNEMONIC_PSHUFB, ZYDIS_MNEMONIC_PUNPCKHBW, ZYDIS_MNEMONIC_PUNPCKHWD, ZYDIS_MNEMONIC_PUNPCKHDQ,
             ZYDIS_MNEMONIC_PACKSSWB, ZYDIS_MNEMONIC_PACKSSDW, ZYDIS_MNEMONIC_PACKUSWB})
        two_operands(c, m);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PUNPCKLBW, ZYDIS_MNEMONIC_PUNPCKLWD, ZYDIS_MNEMONIC_PUNPCKLDQ}) two_operands(c, m, 4);
    many_registers(c, ZYDIS_MNEMONIC_PCMPEQD, 3);
    many_registers(c, ZYDIS_MNEMONIC_PADDB, 1);        // which register is which
}

void shifts(Cases& c) {
    static constexpr struct { ZydisMnemonic mnemonic; int64_t width; } kShifts[] = {
        {ZYDIS_MNEMONIC_PSLLW, 16}, {ZYDIS_MNEMONIC_PSLLD, 32}, {ZYDIS_MNEMONIC_PSLLQ, 64}, {ZYDIS_MNEMONIC_PSRLW, 16}, {ZYDIS_MNEMONIC_PSRLD, 32},
        {ZYDIS_MNEMONIC_PSRLQ, 64}, {ZYDIS_MNEMONIC_PSRAW, 16}, {ZYDIS_MNEMONIC_PSRAD, 32}};
    for (const auto& s : kShifts) {
        two_operands(c, s.mnemonic);                   // the count is 64 bits wide: most of them are far too large, half of them negative if they had a sign
        for (const unsigned apart : {3u, 4u, 7u}) many_registers(c, s.mnemonic, apart);
        for (const int64_t count : {int64_t(0), int64_t(1), s.width / 2 - 1, s.width / 2, s.width - 1, s.width, s.width + 1, int64_t(128), int64_t(255)})
            c.add(s.mnemonic, {mm(7), imm(count)});
        c.add(s.mnemonic, {mm(0), imm(3)});
        c.add(s.mnemonic, {mm(4), imm(5)});
    }
}

void immediates(Cases& c) {
    for (const unsigned i : {0x00u, 0x1Bu, 0x39u, 0x4Eu, 0x72u, 0x93u, 0xB1u, 0xD8u, 0xE4u, 0xFFu}) with_immediate(c, ZYDIS_MNEMONIC_PSHUFW, i);
    for (const unsigned i : {0u, 1u, 3u, 4u, 7u, 8u, 9u, 12u, 15u, 16u, 17u, 24u, 128u, 255u}) with_immediate(c, ZYDIS_MNEMONIC_PALIGNR, i);
}

// Elements and signs to and from general registers. Immediates past the last element: the bits above the two that count are ignored.
void elements(Cases& c) {
    for (const unsigned place : {0u, 1u, 2u, 3u, 5u, 0xFEu}) {
        c.add(ZYDIS_MNEMONIC_PEXTRW, {gpr(32, 0), mm(1), imm(place)});         // the rest of rax becomes 0
        c.add(ZYDIS_MNEMONIC_PEXTRW, {gpr(32, 13), mm(6), imm(place)});
        c.add(ZYDIS_MNEMONIC_PINSRW, {mm(0), gpr(32, 1), imm(place)});
        c.add(ZYDIS_MNEMONIC_PINSRW, {mm(6), gpr(32, 13), imm(place)});
        c.add(ZYDIS_MNEMONIC_PINSRW, {mm(3), data(2), imm(place)});
        c.add(ZYDIS_MNEMONIC_PINSRW, {mm(5), data(2, 0x43), imm(place)});
    }
    c.add(ZYDIS_MNEMONIC_PINSRW, {mm(3), data_indexed(2, 8), imm(1)});
    c.add(ZYDIS_MNEMONIC_PINSRW, {mm(3), on_stack(2), imm(1)});
    for (const unsigned i : {0u, 5u, 9u, 15u}) c.add(ZYDIS_MNEMONIC_PMOVMSKB, {gpr(32, i), mm(7 - i % 8)});
    c.bytes({0x48, 0x0F, 0xC5, 0xC1, 0x02});           // pextrw rax, mm1, 2
    c.bytes({0x48, 0x0F, 0xC4, 0xC1, 0x03});           // pinsrw mm0, rcx, 3
    c.bytes({0x48, 0x0F, 0xD7, 0xC1});                 // pmovmskb rax, mm1
}

void moves(Cases& c) {
    for (unsigned i = 0; i < 8; ++i) {
        c.add(ZYDIS_MNEMONIC_MOVQ, {mm(i), mm((i + 3) % 8)});
        c.add(ZYDIS_MNEMONIC_MOVQ, {mm(i), data(8)});
        c.add(ZYDIS_MNEMONIC_MOVQ, {data(8), mm(i)});
        c.add(ZYDIS_MNEMONIC_MOVD, {mm(i), gpr(32, 15 - i)});
        c.add(ZYDIS_MNEMONIC_MOVD, {gpr(32, 15 - i), mm(i)});                  // the upper half of the register becomes 0
        c.add(ZYDIS_MNEMONIC_MOVQ2DQ, {xmm(15 - i), mm(i)});
        c.add(ZYDIS_MNEMONIC_MOVDQ2Q, {mm(i), xmm(2 * i + 1)});
    }
    c.add(ZYDIS_MNEMONIC_MOVQ, {mm(5), mm(5)});
    for (const unsigned bytes : {4u, 8u}) {
        const ZydisMnemonic m = bytes == 4 ? ZYDIS_MNEMONIC_MOVD : ZYDIS_MNEMONIC_MOVQ;
        for (const Operand& place : {data(bytes), data(bytes, 0x43), data_indexed(bytes, 4), on_stack(bytes)}) {
            c.add(m, {mm(2), place});
            c.add(m, {place, mm(6)});
        }
    }
    c.bytes({0x48, 0x0F, 0x6E, 0xC1});                 // movq mm0, rcx
    c.bytes({0x49, 0x0F, 0x6E, 0xFD});                 // movq mm7, r13
    c.bytes({0x48, 0x0F, 0x7E, 0xC1});                 // movq rcx, mm0
    c.bytes({0x49, 0x0F, 0x7E, 0xFD});                 // movq r13, mm7
    c.bytes({0x48, 0x0F, 0x6E, 0x53, 0x40});           // movq mm2, [rbx + 0x40], the long way
    c.bytes({0x48, 0x0F, 0x7E, 0x53, 0x40});           // movq [rbx + 0x40], mm2
    c.bytes({0x0F, 0x7F, 0xCA});                       // movq mm2, mm1: the encoding that stores
    c.bytes({0x45, 0x0F, 0x6F, 0xCA});                 // movq mm1, mm2: two bits of the prefix that would make them registers 9 and 10 mean nothing here
    c.bytes({0x45, 0x0F, 0xFC, 0xCA});                 // paddb mm1, mm2

    c.add(ZYDIS_MNEMONIC_MOVNTQ, {data(8), mm(3)});
    c.add(ZYDIS_MNEMONIC_MOVNTQ, {data_indexed(8, 8), mm(6)});
    many_registers(c, ZYDIS_MNEMONIC_MASKMOVQ, 0);     // to rdi, which is at no particular alignment
    many_registers(c, ZYDIS_MNEMONIC_MASKMOVQ, 5);
}

void conversions(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTPI2PS, ZYDIS_MNEMONIC_CVTPI2PD}) {
        for (unsigned i = 0; i < 8; ++i) c.add(m, {xmm(2 * i), mm(7 - i)});
        c.add(m, {xmm(1), data(8)});
        c.add(m, {xmm(9), data(8, 0x43)});
        c.add(m, {xmm(3), on_stack(8)});
    }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTPS2PI, ZYDIS_MNEMONIC_CVTTPS2PI, ZYDIS_MNEMONIC_CVTPD2PI, ZYDIS_MNEMONIC_CVTTPD2PI}) {
        const unsigned bytes = m == ZYDIS_MNEMONIC_CVTPS2PI || m == ZYDIS_MNEMONIC_CVTTPS2PI ? 8 : 16;
        for (unsigned i = 0; i < 8; ++i) c.add(m, {mm(i), xmm(15 - 2 * i)});
        c.add(m, {mm(4), data(bytes)});                // 16 bytes have to be at a multiple of 16
        c.add(m, {mm(1), on_stack(bytes)});
        if (bytes == 8) c.add(m, {mm(2), data(8, 0x43)});
    }
}

// Every encoding with an MMX register goes through the tool once: a form that it does not translate is a mistake of the family. The cases above are a list, and what is missing
// from a list does not show in it. What 3DNow! added, femms for one, is not on the console and has to be refused.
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
    std::set<ZydisMnemonic> translated;
    std::set<std::string> wrong;
    unsigned forms = 0;
    for (const uint8_t map : {0x00, 0x38, 0x3A})                             // 0F, 0F 38, 0F 3A
        for (const uint8_t prefix : {0x00, 0x66, 0xF2, 0xF3})
            for (const uint8_t rex : {0x00, 0x48})
                for (unsigned opcode = 0; opcode < 256; ++opcode)
                    for (unsigned modrm = 0; modrm < 16; ++modrm) {          // eight values of reg, with [rbx] and with register 2
                        std::vector<uint8_t> code;
                        if (prefix) code.push_back(prefix);
                        if (rex) code.push_back(rex);
                        code.push_back(0x0F);
                        if (map) code.push_back(map);
                        code.push_back(uint8_t(opcode));
                        code.push_back(uint8_t((modrm & 8 ? 0xC2 : 0x03) | (modrm & 7) << 3));
                        code.resize(16, 0x21);
                        std::copy(code.begin(), code.end(), program.image.memory.begin());
                        if (!tool::decode(program.image, 0, d)) continue;
                        const ZydisMnemonic m = d.info.mnemonic;
                        // cvtpi2ps and cvtpi2pd from memory have no such register, and are this family's all the same.
                        bool mmx = m == ZYDIS_MNEMONIC_EMMS || m == ZYDIS_MNEMONIC_FEMMS || m == ZYDIS_MNEMONIC_CVTPI2PS || m == ZYDIS_MNEMONIC_CVTPI2PD;
                        for (unsigned i = 0; i < d.info.operand_count; ++i)
                            mmx |= d.operands[i].type == ZYDIS_OPERAND_TYPE_REGISTER && ZydisRegisterGetClass(d.operands[i].reg.value) == ZYDIS_REGCLASS_MMX;
                        if (!mmx) continue;
                        const bool ours = d.info.meta.isa_set != ZYDIS_ISA_SET_AMD3DNOW;
                        tool::Output out;
                        tool::Emit e(program, function, step, d, out);
                        const bool accepted = tool::registry().emit(e) && out.problems.empty() && !out.text.empty();
                        ++forms;
                        if (accepted) translated.insert(m);
                        if (accepted != ours) wrong.insert(tool::text_of(d) + (ours ? ": not translated" : ": translated, and it is not on the console"));
                    }
    for (const std::string& w : wrong) std::printf("%s\n", w.c_str());
    std::printf("%u encodings of MMX, %zu mnemonics translated, %zu mistakes\n", forms, translated.size(), wrong.size());
    c.refused += unsigned(wrong.size());
}

}  // namespace

void add_cases(Cases& c) {
    one_operation_per_lane(c);
    shifts(c);
    immediates(c);
    elements(c);
    moves(c);
    conversions(c);
    c.bytes({0x0F, 0x77});                             // emms
    every_form(c);
}

}  // namespace nue::x64test
