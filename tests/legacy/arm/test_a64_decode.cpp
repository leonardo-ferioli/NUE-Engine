// The 64-bit decoder: every row of the table, words that are no instructions, where branches and addresses point, and the start of a real module's shape (section 13.2 of
// the notes on the Switch, rewritten as words of ours).
#include "a64/insn.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::arm::tool;
using namespace nue::legacy::arm::tool::a64;

TEST_CASE(every_row) {
    struct Word { uint32_t word; A64Op op; const char* text; };
#define WORD(word, op, text) {word, A64Op::op, text},
    static const Word kWords[] = {
#include "a64/scalar/decode_words.inc"
    };
#undef WORD
    std::set<A64Op> seen;
    for (const Word& w : kWords) {
        const Insn i = decode(0x1000, w.word);
        seen.insert(w.op);
        CHECK(i.valid() == (w.op != A64Op::UDF));
        if (i.op() != w.op) { CHECK(!"another row"); std::printf("  %08x is %s, and we say %s\n", w.word, w.text, format(i).c_str()); }
    }
    CHECK_EQ(seen.size(), sizeof kWords / sizeof kWords[0]);
    CHECK_EQ(seen.size(), 681u);
}

TEST_CASE(no_instructions) {
    static const uint32_t kData[] = {
        0x3F800000, 0x3F000000, 0xBF800000, 0x40000000, 0x42C80000, 0x40490FDB, 0xBF000000, 0x437F0000, 0x3B808081,         // floats
        0x73696854, 0x73756D20, 0x65622074, 0x656C6970, 0x74612064, 0x67656220, 0x68742066, 0x202C656C, 0x7720676E,         // text
        0x00010000, 0x00012345, 0x00400000, 0xFFFFFFFF, 0xFFFFFFFE, 0xC4001234,                                             // numbers; an instruction of later processors
    };
    for (const uint32_t w : kData) { const Insn i = decode(0, w); CHECK(!i.valid()); CHECK(i.ends_flow()); CHECK_EQ(i.target(), kNoTarget); }
    const Insn zero = decode(0, 0);                                         // udf has a row, and is no instruction either
    CHECK(zero.is(A64Op::UDF) && !zero.valid() && zero.ends_flow());

    static const struct { uint32_t word; const char* what; } kReserved[] = {
        {0x11800000, "add with a shift of 24"}, {0x9240FC20, "and with 64 ones"}, {0x12400020, "and of w with a mask of 64 bits"}, {0x3200FC20, "orr with a full element"},
        {0x52C00000, "movz w, lsl 32"}, {0x13400000, "sbfm w with N"}, {0x53200000, "ubfm w from bit 32"}, {0x53008000, "ubfm w to bit 32"}, {0x13C00000, "extr w with N"},
        {0x13808000, "extr w by 32"}, {0x0A028020, "and w, lsl 32"}, {0x8BC20020, "add with ror"}, {0x0B028020, "add w, lsl 32"}, {0x8B221420, "add with uxtb 5"},
        {0x1AC24C20, "crc32x of w"}, {0x9AC24020, "crc32b of x"}, {0x5AC00C20, "rev of 64 bits in w"}, {0xDC000000, "ldr literal, size 3"}, {0xE9000000, "stp, size 3"},
        {0x69000020, "a store beside ldpsw"}, {0xED000000, "stp of vectors, size 3"}, {0x7CC00020, "ldur q, size 1"}, {0x7DC00020, "ldr q, size 1"}, {0xF8620820, "ldr with uxtb"},
        {0xF8222820, "str with uxth"}, {0xB8E26820, "ldrsw to w"}, {0x48217C02, "casp from an odd register"}, {0x48207C03, "casp to an odd register"},
    };
    for (const auto& r : kReserved) if (decode(0, r.word).valid()) { CHECK(!"reserved"); std::printf("  %08x, %s, is taken for %s\n", r.word, r.what, format(decode(0, r.word)).c_str()); }
}

TEST_CASE(logical_immediates) {
    std::set<uint64_t> wide, narrow;
    uint32_t wide_words = 0, narrow_words = 0;
    for (uint32_t fields = 0; fields < 0x2000; ++fields) {
        uint64_t v;
        if (logical_immediate(0x92000000 | fields << 10, v)) { wide.insert(v); ++wide_words; }
        if (logical_immediate(0x12000000 | fields << 10, v)) { narrow.insert(v); ++narrow_words; CHECK(v >> 32 == 0); }
    }
    // For elements of e bits: e - 1 lengths of the run, e rotations.
    CHECK_EQ(wide.size(), size_t(2 * 1 + 4 * 3 + 8 * 7 + 16 * 15 + 32 * 31 + 64 * 63));
    CHECK_EQ(narrow.size(), size_t(2 * 1 + 4 * 3 + 8 * 7 + 16 * 15 + 32 * 31));
    CHECK(!wide.count(0) && !wide.count(~0ull) && !narrow.count(0) && !narrow.count(0xFFFFFFFF));
    CHECK(wide.count(0x5555555555555555) && wide.count(0x00FF00FF00FF00FF) && wide.count(0x8000000000000001) && wide.count(1) && narrow.count(0x80000001));
    CHECK(wide_words > wide.size() && narrow_words > narrow.size());        // rotations of small elements have bits that nobody reads
    uint64_t v = 0;
    CHECK(logical_immediate(0x92401C20, v) && v == 0xFF);                   // and x0, x1, #0xff
    CHECK(logical_immediate(0x927CEC20, v) && v == 0xFFFFFFFFFFFFFFF0);
    CHECK(logical_immediate(0x12000C20, v) && v == 0x0000000F);
}

TEST_CASE(targets) {
    static const struct { uint32_t offset, word; int64_t target; } kTargets[] = {
        {0x1000, 0x14000000, 0x1000}, {0x1000, 0x17FFFFFF, 0xFFC}, {0x1000, 0x94000400, 0x2000}, {0x1000, 0x97FFF000, -0x3000}, {0, 0x15FFFFFF, 0x7FFFFFC},            // b, bl
        {0x1000, 0x54000040, 0x1008}, {0x1000, 0x54FFFFE1, 0xFFC}, {0x1000, 0xB4000060, 0x100C}, {0x1000, 0x35FFFFA4, 0xFF4}, {0x1000, 0x547FFFE0, 0x100FFC},           // b.cond, cbz, cbnz
        {0x1000, 0x3600005F, 0x1008}, {0x1000, 0xB70FFFFF, 0xFFC}, {0x1000, 0x3603FFE0, 0x8FFC},                                                                        // tbz, tbnz
        {0x1234, 0x10000000, 0x1234}, {0x1234, 0x70FFFFE0, 0x1233}, {0x1234, 0x30000020, 0x1239},                                                                       // adr
        {0x1FFC, 0x90000000, 0x1000}, {0x1FFC, 0xB0000000, 0x2000}, {0x1FFC, 0xF0FFFFE0, 0}, {0x1FFC, 0xD0FFFFE0, -0x1000}, {0x3000, 0xF0000003, 0x6000},               // adrp
        {0x1000, 0x58000040, 0x1008}, {0x1000, 0x18FFFFE0, 0xFFC}, {0x1000, 0x98000040, 0x1008}, {0x1000, 0x9C000040, 0x1008}, {0x1000, 0xD8000040, 0x1008},            // literals
        {0x1000, 0xD61F0100, kNoTarget}, {0x1000, 0xD63F0100, kNoTarget}, {0x1000, 0xD65F03C0, kNoTarget}, {0x1000, 0x8B020020, kNoTarget},
    };
    for (const auto& t : kTargets) {
        const int64_t is = decode(t.offset, t.word).target();
        if (is != t.target) std::printf("  %08x at %x\n", t.word, t.offset);
        CHECK_EQ(is, t.target);
    }
    CHECK(decode(0, 0x14000000).ends_flow() && decode(0, 0xD61F0100).ends_flow() && decode(0, 0xD65F03C0).ends_flow() && decode(0, 0xD4200000).ends_flow());
    CHECK(!decode(0, 0x94000000).ends_flow() && !decode(0, 0xD63F0100).ends_flow() && !decode(0, 0x54000040).ends_flow() && !decode(0, 0xD4000001).ends_flow());
}

// The first words of an executable of a small title: its entry gets an argument block and a thread, asks the kernel two things, calls through a stub and ends.
TEST_CASE(a_module) {
    static const struct { uint32_t offset, word; A64Op op; int64_t target; } kModule[] = {
        {0x08, 0xA9BE7BFD, A64Op::STP_LDP_gen, kNoTarget}, {0x0C, 0xA90153F3, A64Op::STP_LDP_gen, kNoTarget}, {0x10, 0xAA0103F3, A64Op::ORR_shift, kNoTarget}, {0x14, 0xB0000000, A64Op::ADRP, 0x1000},
        {0x18, 0x91010000, A64Op::ADD_imm, kNoTarget}, {0x1C, 0xD28002A1, A64Op::MOVZ, kNoTarget}, {0x20, 0xD40004E1, A64Op::SVC, kNoTarget}, {0x24, 0xD2800500, A64Op::MOVZ, kNoTarget},
        {0x28, 0xD2800041, A64Op::MOVZ, kNoTarget}, {0x2C, 0x9400000B, A64Op::BL, 0x58}, {0x30, 0xAA0003F4, A64Op::ORR_shift, kNoTarget}, {0x34, 0xD0000002, A64Op::ADRP, 0x2000},
        {0x38, 0x91082042, A64Op::ADD_imm, kNoTarget}, {0x3C, 0xF9400042, A64Op::STRx_LDRx_imm_2, kNoTarget}, {0x40, 0xB9000054, A64Op::STRx_LDRx_imm_2, kNoTarget},
        {0x44, 0xA94153F3, A64Op::STP_LDP_gen, kNoTarget}, {0x48, 0xA8C27BFD, A64Op::STP_LDP_gen, kNoTarget}, {0x4C, 0xD40000E1, A64Op::SVC, kNoTarget}, {0x50, 0x14000000, A64Op::B_uncond, 0x50},
        {0x54, 0xD65F03C0, A64Op::RET, kNoTarget}, {0x58, 0xD0000010, A64Op::ADRP, 0x2000}, {0x5C, 0xF9410211, A64Op::STRx_LDRx_imm_2, kNoTarget}, {0x60, 0x91080210, A64Op::ADD_imm, kNoTarget},
        {0x64, 0xD61F0220, A64Op::BR, kNoTarget},
    };
    for (const auto& m : kModule) { const Insn i = decode(m.offset, m.word); CHECK(i.is(m.op)); CHECK_EQ(i.target(), m.target); }
    const Insn call = decode(0x20, 0xD40004E1);
    CHECK_EQ(call.field('i'), 0x27u);
    const Insn load = decode(0x5C, 0xF9410211);
    CHECK_EQ(load.field('n'), 16u);
    CHECK_EQ(load.field('t'), 17u);
    CHECK_EQ(load.bits(21, 10) * 8, 0x200u);
    const std::string text = format(load);
    CHECK_STR(text.c_str(), "f9410211 STRx/LDRx (immediate)");
    CHECK_EQ(decode(0, 0xA9BE7BFD).signed_bits(21, 15) * 8, -32);
}

TEST_MAIN_BEGIN
RUN(every_row);
RUN(no_instructions);
RUN(logical_immediates);
RUN(targets);
RUN(a_module);
TEST_MAIN_END
