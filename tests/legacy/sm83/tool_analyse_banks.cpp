// Which bank is at 4000 when control goes there: the registers of the mappers, and how what is known of them travels with jumps and calls.
#include "analyse/rom_view.hpp"
#include "analyse_support.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static std::vector<uint8_t> blank(unsigned banks, uint8_t type) {
    std::vector<uint8_t> rom(size_t(banks) * 0x4000);
    rom[0x147] = type;
    return rom;
}

TEST_CASE(mapper_registers) {
    {
        const std::vector<uint8_t> rom = blank(128, 0x01);
        const RomView v(rom);
        CHECK(v.mapper() == Mapper::mbc1 && v.banks() == 128 && v.low_window_changes());
        CHECK(v.selected_by(0x1FFF) == Register::none && v.selected_by(0x2000) == Register::low && v.selected_by(0x3FFF) == Register::low);
        CHECK(v.selected_by(0x4000) == Register::high && v.selected_by(0x6000) == Register::mode && v.selected_by(0x8000) == Register::none);
        CHECK_EQ(v.shown(1, {0, 0, 0}), 1);
        CHECK_EQ(v.shown(1, {0x20, 1, 0}), 0x21);                  // five bits count, and they are zero
        CHECK_EQ(v.shown(1, {0x12, 2, 1}), 0x52);
        CHECK_EQ(v.shown(1, {0x12, -1, 1}), -1);
        CHECK_EQ(v.shown(1, {-1, 0, 0}), -1);
        CHECK_EQ(v.shown(0, {0x12, 2, 0}), 0);
        CHECK_EQ(v.shown(0, {0x12, 2, 1}), 0x40);
        CHECK_EQ(v.shown(0, {-1, -1, 0}), 0);
        CHECK_EQ(v.shown(0, {1, -1, 1}), -1);
        CHECK_EQ(v.shown(0, {1, 1, -1}), -1);
        for (unsigned bank = 1; bank < 128; ++bank) if (bank & 0x1F) CHECK_EQ(v.shown(1, v.showing(uint16_t(bank))), int(bank));
    }
    {
        const std::vector<uint8_t> rom = blank(32, 0x03);          // the upper register has nothing to choose
        const RomView v(rom);
        CHECK(!v.low_window_changes() && v.selected_by(0x4000) == Register::none && v.selected_by(0x6000) == Register::none);
        CHECK_EQ(v.shown(1, {0x25, -1, -1}), 5);
        CHECK_EQ(v.shown(0, {5, -1, -1}), 0);
    }
    {
        std::vector<uint8_t> rom = blank(64, 0x01);                // several games: what is at 0104 is there again in bank 10
        for (unsigned n = 0; n < 48; ++n) rom[0x104 + n] = rom[0x40104 + n] = uint8_t(n * 5);
        const RomView v(rom);
        CHECK(v.mapper() == Mapper::mbc1_multi);
        CHECK_EQ(v.shown(1, {0x12, 1, 0}), 0x12);
        CHECK_EQ(v.shown(1, {0x10, 1, 0}), 0x10);                  // the zero is looked for in five bits, and four count
        CHECK_EQ(v.shown(1, {0x00, 1, 0}), 0x11);
        CHECK_EQ(v.shown(0, {1, 2, 1}), 0x20);
        rom[0x40105] = 0;
        CHECK(RomView(rom).mapper() == Mapper::mbc1);
    }
    {
        const std::vector<uint8_t> rom = blank(16, 0x06);
        const RomView v(rom);
        CHECK(v.mapper() == Mapper::mbc2);
        CHECK(v.selected_by(0x2000) == Register::none && v.selected_by(0x2100) == Register::low && v.selected_by(0x0100) == Register::low && v.selected_by(0x4100) == Register::none);
        CHECK_EQ(v.shown(1, {0x10, -1, -1}), 1);
        CHECK_EQ(v.shown(1, {0x1F, -1, -1}), 15);
    }
    {
        const std::vector<uint8_t> rom = blank(128, 0x13);
        const RomView v(rom);
        CHECK(v.mapper() == Mapper::mbc3 && v.selected_by(0x3000) == Register::low && v.selected_by(0x4000) == Register::none);
        CHECK_EQ(v.shown(1, {0x80, -1, -1}), 1);
        CHECK_EQ(v.shown(1, {0x60, -1, -1}), 0x60);
        const std::vector<uint8_t> large = blank(256, 0x13);
        CHECK_EQ(RomView(large).shown(1, {0x80, -1, -1}), 0x80);
    }
    {
        const std::vector<uint8_t> rom = blank(512, 0x19);
        const RomView v(rom);
        CHECK(v.mapper() == Mapper::mbc5 && v.selected_by(0x2FFF) == Register::low && v.selected_by(0x3000) == Register::high && v.selected_by(0x4000) == Register::none);
        CHECK_EQ(v.shown(1, {0, 0, -1}), 0);                       // the only one that shows bank 0 there
        CHECK_EQ(v.shown(1, {5, 1, -1}), 0x105);
        CHECK_EQ(v.shown(1, {5, -1, -1}), -1);
        const std::vector<uint8_t> small = blank(64, 0x1B);
        CHECK(RomView(small).selected_by(0x3000) == Register::none);
        CHECK_EQ(RomView(small).shown(1, {0x45, -1, -1}), 5);
    }
    {
        const std::vector<uint8_t> rom = blank(2, 0x00), wrong = blank(4, 0x00), other = blank(64, 0x0B);
        CHECK(RomView(rom).mapper() == Mapper::none && RomView(rom).selected_by(0x2000) == Register::none);
        CHECK_EQ(RomView(rom).shown(1, {}), 1);
        CHECK(RomView(wrong).mapper() == Mapper::mbc5);            // no mapper and 64 KiB: the header is wrong
        CHECK(RomView(other).mapper() == Mapper::other && RomView(other).selected_by(0x2000) == Register::none);
        CHECK_EQ(RomView(other).shown(1, {5, 0, 0}), -1);
    }
}

// The first mapper in its second mode: the code goes on in bank 20, seen at 0000. The assembler puts what is at 41xx of that bank where 01xx of it is.
TEST_CASE(bank_20_at_0000) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD A,01
LD (6000),A
LD (4000),A
DB D3
@20:415B
CALL 0200
stop:
JR stop
@20:4200
LD B,22
LD A,02
LD (2000),A
CALL 4000
RET
@22:4000
LD C,33
RET
@2:4000
DB D3
)", 64, 0x01);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "0150", "015B");
    a.expect(0x20, "015B", "0160");
    a.expect(0x20, "0200", "020B");
    a.expect(0x22, "4000", "4003");
    CHECK(a.exact());
    CHECK(a.open({}));
    CHECK(a.found(0x22, "4000", Found::far_call));
}

// The bank is set in one routine and used behind it, in another, and by one that two others call with a bank each.
TEST_CASE(bank_from_another_routine) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD A,03
CALL set
CALL 4010
CALL helper
LD A,04
CALL set
CALL helper
LD HL,2000
LD (HL),05
JP 4000
set:
LD (C000),A
LD (2000),A
RET
helper:
INC E
JR Z,over
INC E
over:
CALL 4000
RET
@3:4000
LD B,03
RET
@3:4010
INC B
JP 4000
@4:4000
LD B,04
RET
@5:4000
stop:
JR stop
@6:4000
LD B,06
RET
)", 8, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "017D");
    a.expect(3, "4000", "4003");
    a.expect(3, "4010", "4014");
    a.expect(4, "4000", "4003");
    a.expect(5, "4000", "4002");
    CHECK_EQ(int(a.at(0, "helper").address), 0x0175);
    CHECK(a.exact());
    CHECK(a.open({}));
}

// Nobody knows the bank, but CP says which one it is on one of the two ways.
TEST_CASE(compared) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LDH A,(90)
LD (2000),A
CP A,06
JR NZ,other
CALL 4000
other:
LDH A,(90)
CP A,05
JR Z,five
JR other
five:
LD (2000),A
JP 4000
@5:4000
INC C
RET
@6:4000
INC D
RET
@7:4000
INC E
RET
)", 8, 0x13);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "016A");
    a.expect(5, "4000", "4002");
    a.expect(6, "4000", "4002");
    CHECK_EQ(int(a.at(0, "five").address), 0x0164);
    CHECK(a.exact());
    CHECK(a.open({}));
}

// Banks that begin with the same row of jumps, called with a bank that comes out of memory.
TEST_CASE(rows_in_several_banks) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LDH A,(90)
LD (2000),A
CALL 4003
stop:
JR stop
@1:4000
JP a1
JP a2
JP a3
a1:
INC B
RET
a2:
INC C
RET
a3:
INC D
RET
@2:4000
JP b1
JP b2
JP a3
JP b4
b1:
INC B
b2:
INC C
b4:
RET
@3:4000
JP a1
LD A,05
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015A");
    a.expect(1, "4000", "400F");
    a.expect(2, "4000", "400F");
    CHECK(a.exact());
    CHECK(a.open({}));
}

TEST_CASE(bank_that_nobody_knows) {
    Analysed a(R"(
@0:0040
CALL 4000
RETI
@0:0100
JP main
@0:0150
main:
LDH A,(90)
LD (2000),A
CALL 4000
stop:
JR stop
@1:4000
INC B
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "0040", "0044");
    a.expect(0, "main", "015A");
    CHECK(a.exact());
    CHECK(a.open({{0, "0040"}, {0, "0155"}}));

    // With two banks there is only one that it can be.
    Analysed b("@0:0040\nCALL 4000\nRETI\n@0:0100\nJP 0150\n@0:0150\nstop:\nJR stop\n@1:4000\nINC B\nRET\n", 2, 0x01);
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "0040", "0044");
    b.expect(0, "0150", "0152");
    b.expect(1, "4000", "4002");
    CHECK(b.exact());
    CHECK(b.open({}));
}

// Code in the window has another bank put in its place, by itself and by a routine: it goes on there at the next address. One that it does not know is taken for its own.
TEST_CASE(bank_under_the_code) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
JP 4000
set:
LD (2000),A
RET
@1:4000
LD A,02
CALL set
DB D3
@2:4005
INC C
LD A,03
LD (2000),A
DB D3
@3:400B
LDH A,(90)
LD (2000),A
INC D
stop:
JR stop
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0157");
    a.expect(1, "4000", "4005");
    a.expect(2, "4005", "400B");
    a.expect(3, "400B", "4013");
    CHECK(a.exact());
    CHECK(a.open({{3, "400D"}}));
}

// 8 MiB: the ninth bit of the bank has a register of its own.
TEST_CASE(nine_bits) {
    Analysed a(R"(
@0:0100
JP main
@0:0150
main:
LD A,05
LD HL,4000
CALL far
stop:
JR stop
far:
LD (2000),A
LD A,01
LD (3000),A
JP HL
@5:4000
DB D3
@105:4000
INC B
RET
)", 512, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0163");
    a.expect(0x105, "4000", "4002");
    CHECK(a.exact());
    CHECK(a.open({}));
}

TEST_MAIN_BEGIN
RUN(mapper_registers);
RUN(bank_20_at_0000);
RUN(bank_from_another_routine);
RUN(compared);
RUN(rows_in_several_banks);
RUN(bank_that_nobody_knows);
RUN(bank_under_the_code);
RUN(nine_bits);
TEST_MAIN_END
