// The rows of the instruction set: lengths and cycles against tables written down in another form (rows of the published opcode table, gbdev/gb-opcodes, CC0), all 500 texts different, and the texts that the
// assembler of the tests reads back.
#include "asm/assembler.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::isa;

// By opcode, sixteen in a line; 0: missing. The prefix CB counts 0 here.
static const char* const kLengths[16] = {"1311112131111121", "2311112121111121", "2311112121111121", "2311112121111121", "1111111111111111", "1111111111111111", "1111111111111111", "1111111111111111",
                                         "1111111111111111", "1111111111111111", "1111111111111111", "1111111111111111", "1133312111303321", "1130312111303021", "2110012121300021", "2111012121310021"};
static const char* const kCycles[16] = {"1322112152221121", "1322112132221121", "2322112122221121", "2322333122221121", "1111112111111121", "1111112111111121", "1111112111111121", "2222221211111121",
                                         "1111112111111121", "1111112111111121", "1111112111111121", "1111112111111121", "2334342424303624", "2330342424303024", "3320042441400024", "3321042432410024"};

TEST_CASE(lengths_and_cycles) {
    unsigned exist = 0;
    for (unsigned op = 0; op < 256; ++op) {
        const Row r = row(op);
        exist += (r.flags & kExists) != 0;
        if (int(r.length) != kLengths[op >> 4][op & 15] - '0' || int(r.cycles) != kCycles[op >> 4][op & 15] - '0') std::printf("  opcode %02X\n", op);
        CHECK_EQ(int(r.length), kLengths[op >> 4][op & 15] - '0');
        CHECK_EQ(int(r.cycles), kCycles[op >> 4][op & 15] - '0');
        const bool conditional = (r.flags & kConditional) != 0;
        CHECK_EQ(int(r.cycles_taken), int(r.cycles) + (!conditional ? 0 : r.flags & kCall || r.flags & kReturn ? 3 : 1));
    }
    CHECK_EQ(exist, 244u);
    for (unsigned op = 0x100; op < 0x200; ++op) {
        const Row r = row(op);
        CHECK_EQ(int(r.length), 2);
        CHECK_EQ(int(r.cycles), (op & 7) != 6 ? 2 : (op & 0xC0) == 0x40 ? 3 : 4);
    }
}

TEST_CASE(texts) {
    std::set<std::string> all;
    for (unsigned op = 0; op < 512; ++op) {
        const std::string t = text(op);
        CHECK_EQ(t.empty(), (row(op).flags & kExists) == 0);
        if (!t.empty()) CHECK(all.insert(t).second);
    }
    CHECK_EQ(all.size(), size_t(500));
    CHECK(text(0x22) == "LD (HL+),A" && text(0xE8) == "ADD SP,e8" && text(0xF8) == "LD HL,SP+e8" && text(0xE9) == "JP HL" && text(0x1CB) == "SET 1,E" && text(0xFF) == "RST 38" && text(0xC4) == "CALL NZ,n16");
}

TEST_CASE(decoding) {
    const uint8_t jr[3] = {0x20, 0xFD, 0}, call[3] = {0xCD, 0x34, 0x12}, rst[3] = {0xEF, 0, 0}, cb[3] = {0xCB, 0x7F, 0}, bad[3] = {0xDD, 0, 0}, ldh[3] = {0xE0, 0x46, 0};
    CHECK_EQ(int(decode(0x150, jr).target()), 0x14F);
    CHECK_EQ(int(decode(0x150, jr).next()), 0x152);
    CHECK(decode(0x150, jr).text() == "JR NZ,014F");
    CHECK_EQ(int(decode(0x150, call).target()), 0x1234);
    CHECK(decode(0x150, call).text() == "CALL 1234");
    CHECK_EQ(int(decode(0x150, rst).target()), 0x28);
    CHECK(decode(0x150, cb).text() == "BIT 7,A" && decode(0x150, cb).length == 2 && decode(0x150, cb).opcode == 0x17F);
    CHECK(!(decode(0x150, bad).flags & kExists) && decode(0x150, bad).length == 1 && decode(0x150, bad).text() == "DB DD");
    CHECK(decode(0x150, ldh).text() == "LDH (46),A");
}

TEST_CASE(the_assembler_reads_what_the_decoder_writes) {
    for (unsigned op = 0; op < 512; ++op) {
        if (!(row(op).flags & kExists)) continue;
        uint8_t bytes[3] = {uint8_t(op & 0x100 ? 0xCB : op), uint8_t(op & 0x100 ? op : 0x12), 0x34};
        const Instruction i = decode(0x200, bytes);
        const std::vector<uint8_t> rom = test::make_rom("@0:0200\n" + ((i.flags & kRelative) ? "@0:0214\nthere:\n@0:0200\n" + text(op).substr(0, text(op).size() - 2) + "there" : i.text()) + "\n", 2);
        const unsigned length = op == 0x10 ? 1 : i.length;
        bool same = true;
        for (unsigned b = 0; b < length; ++b) same = same && rom[0x200 + b] == bytes[b];
        if (!same) std::printf("  %s: %02X %02X %02X\n", i.text().c_str(), rom[0x200], rom[0x201], rom[0x202]);
        CHECK(same);
    }
}

TEST_MAIN_BEGIN
RUN(lengths_and_cycles);
RUN(texts);
RUN(decoding);
RUN(the_assembler_reads_what_the_decoder_writes);
TEST_MAIN_END
