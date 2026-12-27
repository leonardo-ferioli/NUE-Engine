// The system family (src/legacy/x64/recomp/emit_system.cpp): AES, the carry-less product, the string compares, SSE4A, ldmxcsr and stmxcsr. Everything is compared to the bit,
// all 256 of each vector and all six flags. SSE4A is AMD's: run_cases.cpp leaves its cases out where the processor does not have it.
//
// Not here: fxsave, xsave and their kin, whose images have fields of the host's own (test_system.cpp), and the instructions whose answer is the console's or the host's (cpuid,
// rdtsc, syscall, traps), which pipeline/ has.
#include "cases.hpp"
#include "recomp/families.h"
#include "recomp/output.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <set>

namespace nue::x64test {
namespace {

namespace tool = nue::x64recomp;

Operand on_stack(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RSP, 0x20); }

// ---- AES, carry-less product

void blocks(Cases& c) {
    // op d, s: other registers, the destination itself, 16 bytes of memory at a multiple of 16. The VEX forms op d, a, s take memory anywhere.
    const auto two = [&](ZydisMnemonic m, std::initializer_list<unsigned> immediates) {
        for (const unsigned i : immediates) {
            const auto add = [&](const Operand& d, const Operand& s) { if (i == ~0u) c.add(m, {d, s}); else c.add(m, {d, s, imm(i)}); };
            add(xmm(0), xmm(1));
            add(xmm(9), xmm(14));
            add(xmm(3), xmm(12));
            add(xmm(5), xmm(5));
            add(xmm(2), data(16));
            add(xmm(11), on_stack(16));
        }
    };
    const auto three = [&](ZydisMnemonic m, std::initializer_list<unsigned> immediates) {
        for (const unsigned i : immediates) {
            const auto add = [&](const Operand& d, const Operand& a, const Operand& s) { if (i == ~0u) c.add(m, {d, a, s}); else c.add(m, {d, a, s, imm(i)}); };
            add(xmm(0), xmm(1), xmm(2));
            add(xmm(7), xmm(15), xmm(9));
            add(xmm(3), xmm(3), xmm(4));
            add(xmm(13), xmm(6), xmm(13));
            add(xmm(12), xmm(12), xmm(12));
            add(xmm(10), xmm(11), xmm(11));
            add(xmm(2), xmm(8), data(16));
            add(xmm(4), xmm(4), data(16, 0x43));
            add(xmm(14), xmm(5), data_indexed(16, 8));
        }
    };
    const std::initializer_list<unsigned> none = {~0u}, constants = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1B, 0x20, 0x36, 0x40, 0x80, 0xFF};
    const std::initializer_list<unsigned> halves = {0x00, 0x01, 0x10, 0x11, 0xEE, 0xFF, 0xA5};                     // bits 0 and 4 only
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_AESENC, ZYDIS_MNEMONIC_AESENCLAST, ZYDIS_MNEMONIC_AESDEC, ZYDIS_MNEMONIC_AESDECLAST, ZYDIS_MNEMONIC_AESIMC}) two(m, none);
    two(ZYDIS_MNEMONIC_AESKEYGENASSIST, constants);
    two(ZYDIS_MNEMONIC_PCLMULQDQ, halves);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VAESENC, ZYDIS_MNEMONIC_VAESENCLAST, ZYDIS_MNEMONIC_VAESDEC, ZYDIS_MNEMONIC_VAESDECLAST}) three(m, none);
    three(ZYDIS_MNEMONIC_VPCLMULQDQ, halves);
    two(ZYDIS_MNEMONIC_VAESIMC, none);
    two(ZYDIS_MNEMONIC_VAESKEYGENASSIST, constants);
    c.add(ZYDIS_MNEMONIC_VAESIMC, {xmm(6), data(16, 0x43)});
    c.add(ZYDIS_MNEMONIC_VAESKEYGENASSIST, {xmm(6), data(16, 0x43), imm(0x1B)});
}

// ---- string compares

void strings(Cases& c) {
    static constexpr struct { ZydisMnemonic legacy, vex; uint8_t opcode; bool lengths; } kCompares[] = {
        {ZYDIS_MNEMONIC_PCMPESTRM, ZYDIS_MNEMONIC_VPCMPESTRM, 0x60, true}, {ZYDIS_MNEMONIC_PCMPESTRI, ZYDIS_MNEMONIC_VPCMPESTRI, 0x61, true},
        {ZYDIS_MNEMONIC_PCMPISTRM, ZYDIS_MNEMONIC_VPCMPISTRM, 0x62, false}, {ZYDIS_MNEMONIC_PCMPISTRI, ZYDIS_MNEMONIC_VPCMPISTRI, 0x63, false}};
    // Each comparison with each kind of element at least once, both ends of the index, both kinds of mask, all negations.
    static constexpr unsigned kSome[] = {0x00, 0x04, 0x0C, 0x18, 0x19, 0x3A, 0x41, 0x46, 0x4B, 0x4D, 0x58, 0x67, 0x72, 0x7D, 0x7F, 0x8E, 0xD5};
    for (const auto& k : kCompares) {
        for (unsigned i = 0; i < 256; ++i) c.add(k.legacy, {xmm(1), xmm(2), imm(i)});
        for (const unsigned i : kSome) {
            c.add(k.legacy, {xmm(0), xmm(13), imm(i)});                    // xmm0 is where the mask goes
            c.add(k.legacy, {xmm(8), xmm(0), imm(i)});
            c.add(k.legacy, {xmm(5), xmm(5), imm(i)});
            c.add(k.legacy, {xmm(3), data(16, 0x43), imm(i)});             // these take memory anywhere, without a VEX prefix too
            c.add(k.legacy, {xmm(10), data_indexed(16, 8), imm(i)});
            c.add(k.vex, {xmm(1), xmm(2), imm(i)});
            c.add(k.vex, {xmm(0), xmm(12), imm(i)});
            c.add(k.vex, {xmm(9), xmm(9), imm(i)});
            c.add(k.vex, {xmm(4), data(16, 0x43), imm(i)});
            if (!k.lengths) continue;                                      // all of rax and rdx: xmm1, xmm2 and xmm3, [rbx+43h]
            c.bytes({0x66, 0x48, 0x0F, 0x3A, k.opcode, 0xCA, uint8_t(i)});
            c.bytes({0x66, 0x48, 0x0F, 0x3A, k.opcode, 0x5B, 0x43, uint8_t(i)});
            c.bytes({0xC4, 0xE3, 0xF9, k.opcode, 0xCA, uint8_t(i)});
        }
    }
}

// ---- SSE4A

void fields(Cases& c) {
    // extrq x, length, index; insertq x, y, length, index. A length of 0 is 64; a field that reaches past bit 63 is not defined by the manual, but all processors agree so far.
    static constexpr uint8_t kLengths[] = {0, 1, 7, 8, 31, 32, 33, 48, 63, 0xC5}, kPlaces[] = {0, 1, 8, 16, 31, 32, 63, 0x44};
    for (const uint8_t length : kLengths)
        for (const uint8_t index : kPlaces) {
            c.bytes({0x66, 0x0F, 0x78, 0xC1, length, index});              // extrq xmm1
            c.bytes({0xF2, 0x0F, 0x78, 0xCA, length, index});              // insertq xmm1, xmm2
        }
    c.bytes({0x66, 0x41, 0x0F, 0x78, 0xC4, 0x11, 0x23});                   // extrq xmm12
    c.bytes({0xF2, 0x45, 0x0F, 0x78, 0xEE, 0x11, 0x23});                   // insertq xmm13, xmm14
    c.bytes({0xF2, 0x0F, 0x78, 0xDB, 0x09, 0x15});                         // insertq xmm3, xmm3
    // The length and the index in the source, which is random: many registers, and themselves.
    for (unsigned i = 0; i < 8; ++i)
        for (const unsigned apart : {0u, 1u, 3u}) {
            const uint8_t modrm = uint8_t(0xC0 | i << 3 | ((i + apart) & 7));
            c.bytes({0x66, 0x0F, 0x79, modrm});                            // extrq
            c.bytes({0xF2, 0x0F, 0x79, modrm});                            // insertq
            c.bytes({0x66, 0x45, 0x0F, 0x79, modrm});                      // the same with registers 8 to 15
            c.bytes({0xF2, 0x45, 0x0F, 0x79, modrm});
        }
    for (const uint8_t prefix : {0xF3, 0xF2}) {                            // movntss, movntsd
        c.bytes({prefix, 0x0F, 0x2B, 0x4B, 0x40});                         // [rbx+40h], xmm1
        c.bytes({prefix, 0x44, 0x0F, 0x2B, 0x4B, 0x43});                   // [rbx+43h], xmm9
        c.bytes({prefix, 0x42, 0x0F, 0x2B, 0x44, 0xE3, 0x10});             // [rbx+r12*8+10h], xmm0
        c.bytes({prefix, 0x0F, 0x2B, 0x5C, 0x24, 0x20});                   // [rsp+20h], xmm3
    }
}

// ---- MXCSR: run_cases.cpp puts valid values into the register and into the memory of these, and compares the register too

void control(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_LDMXCSR, ZYDIS_MNEMONIC_VLDMXCSR, ZYDIS_MNEMONIC_STMXCSR, ZYDIS_MNEMONIC_VSTMXCSR})
        for (const Operand& place : {data(4), data(4, 0x7C), data_indexed(4, 4), on_stack(4)}) c.add(m, {place});
    c.add(ZYDIS_MNEMONIC_STMXCSR, {data(4, 0x43)});
}

// ---- the inside of the tool

// An image with one instruction and what it takes to translate it.
struct Translator {
    tool::Program program;
    const tool::Function function{};
    const tool::Step step{};
    tool::Decoded d;
    explicit Translator(const char* name, size_t bytes) {
        tool::register_all_families();
        program.image.name = name;
        program.image.memory.assign(bytes, 0);
        program.image.sections.assign(1, {"cases", 0, bytes, true, false, true});
    }
    // False: not translated, or with a problem.
    bool translate(tool::Output& out) {
        tool::Emit e(program, function, step, d, out);
        return tool::registry().emit(e) && out.problems.empty() && !out.text.empty();
    }
};

// Whether the console has the instruction and this family translates it (1), or it came later under a name like those (-1), or it is somebody else's (0).
int whose(const tool::Decoded& d) {
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_PCMPESTRI: case ZYDIS_MNEMONIC_PCMPESTRM: case ZYDIS_MNEMONIC_PCMPISTRI: case ZYDIS_MNEMONIC_PCMPISTRM: return 1;
    case ZYDIS_MNEMONIC_VPCMPESTRI: case ZYDIS_MNEMONIC_VPCMPESTRM: case ZYDIS_MNEMONIC_VPCMPISTRI: case ZYDIS_MNEMONIC_VPCMPISTRM: return 1;
    case ZYDIS_MNEMONIC_VLDMXCSR: case ZYDIS_MNEMONIC_VSTMXCSR: return 1;
    case ZYDIS_MNEMONIC_VPCLMULQDQ: return d.info.meta.isa_set == ZYDIS_ISA_SET_AVX ? 1 : -1;
    default: break;
    }
    switch (d.info.meta.isa_set) {
    case ZYDIS_ISA_SET_AES: case ZYDIS_ISA_SET_AVXAES: case ZYDIS_ISA_SET_PCLMULQDQ: case ZYDIS_ISA_SET_SSE4A: case ZYDIS_ISA_SET_SSEMXCSR:
    case ZYDIS_ISA_SET_FXSAVE: case ZYDIS_ISA_SET_FXSAVE64: case ZYDIS_ISA_SET_XSAVE: case ZYDIS_ISA_SET_XSAVEOPT: return 1;
    case ZYDIS_ISA_SET_VAES: case ZYDIS_ISA_SET_VPCLMULQDQ: case ZYDIS_ISA_SET_XSAVEC: return -1;
    default: return 0;
    }
}

// Every encoding of the family goes through the tool once: a form that it does not translate is a mistake, and so is a form that the console does not have and it does
// translate. The cases above are a list, and what is missing from a list does not show in it.
void every_form(Cases& c) {
    Translator t("cases", 16);
    std::set<ZydisMnemonic> translated;
    std::set<std::string> wrong;
    unsigned forms = 0;
    const auto look = [&](std::initializer_list<uint8_t> code) {
        std::fill(t.program.image.memory.begin(), t.program.image.memory.end(), uint8_t(0x21));
        std::copy(code.begin(), code.end(), t.program.image.memory.begin());
        if (!tool::decode(t.program.image, 0, t.d)) return;
        const int owner = whose(t.d);
        if (owner == 0) return;
        tool::Output out;
        const bool accepted = t.translate(out);
        ++forms;
        if (accepted) translated.insert(t.d.info.mnemonic);
        if (accepted != (owner > 0)) wrong.insert(tool::text_of(t.d) + (owner > 0 ? ": not translated" : ": translated, and it is not on the console"));
    };
    for (unsigned opcode = 0; opcode < 256; ++opcode)
        for (unsigned n = 0; n < 16; ++n) {                                  // eight values of reg, with [rbx] and with register 2
            const uint8_t o = uint8_t(opcode), modrm = uint8_t((n & 8 ? 0xC2 : 0x03) | (n & 7) << 3);
            for (const uint8_t prefix : {0x3E, 0x66, 0xF2, 0xF3})            // 3E: a segment that means nothing, in place of no prefix
                for (const uint8_t rex : {0x40, 0x48}) {
                    look({prefix, rex, 0x0F, o, modrm});
                    look({prefix, rex, 0x0F, 0x38, o, modrm});
                    look({prefix, rex, 0x0F, 0x3A, o, modrm});
                }
            for (unsigned map = 1; map <= 3; ++map)
                for (unsigned prefix = 0; prefix < 16; ++prefix)             // W, L and the two bits that stand for 66, F3 and F2
                    for (const unsigned second : {15u, 14u})                 // vvvv: no second operand, or xmm1
                        look({0xC4, uint8_t(0xE0 | map), uint8_t((prefix & 8) << 4 | second << 3 | (prefix & 7)), o, modrm});
        }
    for (const std::string& w : wrong) std::printf("%s\n", w.c_str());
    std::printf("%u encodings of the system family, %zu mnemonics translated, %zu mistakes\n", forms, translated.size(), wrong.size());
    // fxsave fxrstor xsave xrstor xsaveopt, twice each; ldmxcsr stmxcsr, seven of AES and the product, four compares, and all of these with a VEX prefix; four of SSE4A
    static constexpr size_t kMnemonics = 10 + 2 * (2 + 7 + 4) + 4;
    if (translated.size() != kMnemonics) std::printf("%zu mnemonics were expected\n", kMnemonics);
    c.refused += unsigned(wrong.size()) + (translated.size() != kMnemonics);
}

// int 0x29, int 0x2C, ud0, ud1, ud2, hlt, int3: the program stops there, with the instruction's name.
void traps(Cases& c) {
    Translator t("cases", 16);
    static constexpr struct { uint8_t code[3]; const char* name; } kTraps[] = {
        {{0xCD, 0x29, 0x90}, "int 0x29"}, {{0xCD, 0x2C, 0x90}, "int 0x2c"}, {{0xCC, 0x90, 0x90}, "int3"}, {{0xF4, 0x90, 0x90}, "hlt"},
        {{0x0F, 0xFF, 0xC1}, "ud0"}, {{0x0F, 0xB9, 0xC1}, "ud1"}, {{0x0F, 0x0B, 0x90}, "ud2"}};
    for (const auto& k : kTraps) {
        std::copy(std::begin(k.code), std::end(k.code), t.program.image.memory.begin());
        tool::Output out;
        const auto has = [&](const char* part) { return out.text.find(part) != std::string::npos; };
        if (tool::decode(t.program.image, 0, t.d) && t.translate(out) && has("x64_trap(c, (cases_image + 0x0)") && has(k.name)) continue;
        std::printf("%s is not a trap: %s\n", k.name, out.text.c_str());
        ++c.refused;
    }
}

// What test_system.cpp compiles is what the tool writes (system_guest.inc).
void rounding_guest(Cases& c) {
#define NUE_GUEST_CODE(...) #__VA_ARGS__
    static const char* const kExpected =
#include "system_guest.inc"
        ;
#undef NUE_GUEST_CODE
    Assembler a;
    a.op(ZYDIS_MNEMONIC_DIVSS, {xmm(0), xmm(3)});
    a.op(ZYDIS_MNEMONIC_LDMXCSR, {mem(4, ZYDIS_REGISTER_RDI)});
    a.op(ZYDIS_MNEMONIC_DIVSS, {xmm(1), xmm(3)});
    a.op(ZYDIS_MNEMONIC_STMXCSR, {mem(4, ZYDIS_REGISTER_RSI)});
    a.op(ZYDIS_MNEMONIC_LDMXCSR, {mem(4, ZYDIS_REGISTER_RDI, 4)});
    a.op(ZYDIS_MNEMONIC_DIVSS, {xmm(2), xmm(3)});
    Translator t("guest", a.bytes.size());
    t.program.image.memory = a.bytes;
    tool::Output out;
    bool whole = true;
    for (uint64_t at = 0; whole && at < a.bytes.size(); at = t.d.next()) whole = tool::decode(t.program.image, at, t.d) && t.translate(out);
    const auto bare = [](std::string s) { s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char k) { return std::isspace(k) != 0; }), s.end()); return s; };
    if (whole && bare(out.text) == bare(kExpected)) return;
    std::printf("instructions/system_guest.inc is not what the recompiler writes, which is:\n%s", out.text.c_str());
    ++c.refused;
}

}  // namespace

void add_cases(Cases& c) {
    blocks(c);
    strings(c);
    fields(c);
    control(c);
    every_form(c);
    traps(c);
    rounding_guest(c);
}

}  // namespace nue::x64test
