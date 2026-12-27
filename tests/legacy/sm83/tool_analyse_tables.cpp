// Tables of addresses: every way in which programs choose an entry, and what ends a table, since nothing says how long it is.
#include "analyse_support.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static const std::string kStart = "@0:0100\nJP main\n@0:0150\nmain:\n";
static const std::string kTargets = "one:\nINC B\nRET\ntwo:\nINC C\nRET\nthree:\nINC D\nRET\nend:\n";

// The number of the entry comes out of memory. `choose` goes to it; `behind` is what else the program needs.
static void shape(const char* what, const std::string& choose, const std::string& table = "table:\nDW one,two,three\n", const std::string& behind = "") {
    const int before = nue_test::failures();
    Analysed a(kStart + "LD A,(C000)\n" + choose + "code:\n" + table + "over:\n" + kTargets + behind);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "code");
    a.expect(0, "one", "end");
    if (!behind.empty()) a.expect(0, "more", "last");
    CHECK(a.exact());
    CHECK(a.table(0, "code", 3));
    CHECK_EQ(a.analysis.tables.size(), size_t(1));
    CHECK(a.open({}));
    CHECK(a.found(0, "two", Found::table));
    if (nue_test::failures() != before) std::printf("  %s\n", what);
}

static const std::string kGo = "LD A,(HL+)\nLD H,(HL)\nLD L,A\nJP HL\n";

TEST_CASE(shapes) {
    shape("doubled in A, added as a word", "ADD A,A\nLD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo);
    shape("added byte by byte, with ADC", "LD HL,table\nADD A,A\nADD A,L\nLD L,A\nLD A,00\nADC A,H\nLD H,A\n" + kGo);
    shape("the carry on a way of its own", "LD HL,table\nADD A,A\nADD A,L\nLD L,A\nJR NC,same\nINC H\nsame:\n" + kGo);
    shape("the address first, as two numbers", "ADD A,A\nLD C,A\nLD B,00\nLD HL,table\nADD HL,BC\nLD C,(HL)\nINC HL\nLD B,(HL)\nLD H,B\nLD L,C\nJP HL\n");
    shape("doubled in HL, and a RET", "LD L,A\nLD H,00\nADD HL,HL\nLD DE,table\nADD HL,DE\nLD E,(HL)\nINC HL\nLD D,(HL)\nPUSH DE\nRET\n");
    shape("SLA", "LD C,A\nSLA C\nLD B,00\nLD HL,table\nADD HL,BC\n" + kGo);
    shape("counted from one", "DEC A\nADD A,A\nLD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo);
    shape("only some bits", "AND A,07\nADD A,A\nLD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo);
    shape("doubled where nobody sees it", "LD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo);
    shape("entries of four bytes", "ADD A,A\nADD A,A\nLD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo, "table:\nDW one,1111,two,2222,three,3333\n");
    shape("low and high halves apart", "LD C,A\nLD B,00\nLD HL,table\nADD HL,BC\nLD E,(HL)\nLD HL,highs\nADD HL,BC\nLD D,(HL)\nPUSH DE\nRET\n", "table:\nDB one,two,three\nhighs:\nDB 01,01,01\n");
    shape("read by a routine", "LD HL,table\nCALL more\nJP HL\n", "table:\nDW one,two,three\n", "more:\nADD A,A\nLD E,A\nLD D,00\nADD HL,DE\nLD A,(HL+)\nLD H,(HL)\nLD L,A\nRET\nlast:\n");
    shape("a routine jumps, and comes back", "LD HL,table\nCALL more\nstop:\nJR stop\n", "table:\nDW one,two,three\n", "more:\nADD A,A\nLD E,A\nLD D,00\nADD HL,DE\nLD A,(HL+)\nLD H,(HL)\nLD L,A\nJP HL\nlast:\n");
    shape("behind the call", "CALL more\n", "table:\nDW one,two,three\n", "more:\nADD A,A\nPOP HL\nLD E,A\nLD D,00\nADD HL,DE\nLD A,(HL+)\nLD H,(HL)\nLD L,A\nJP HL\nlast:\n");
    // The routine goes through the table in steps, and what it comes to nobody follows: an address that was loaded just before a JP HL is tried.
    shape("a routine that nobody understands", "LD HL,table\nCALL more\nJP HL\n", "table:\nDW one,two,three\n", "more:\nLD C,A\nINC C\nstep:\nLD A,(HL+)\nLD E,A\nLD A,(HL+)\nLD D,A\nDEC C\nJR NZ,step\nLD H,D\nLD L,E\nRET\nlast:\n");
}

// In a bank, with entries in the same bank and in bank 0; and in bank 0, with entries for the bank that is shown then.
TEST_CASE(banks) {
    Analysed a(kStart + R"(
LD A,02
LD (2000),A
JP 4000
low:
INC E
RET
@2:4000
LDH A,(90)
ADD A,A
LD E,A
LD D,00
LD HL,table
ADD HL,DE
LD A,(HL+)
LD H,(HL)
LD L,A
JP HL
table:
DW first,low,second
DB FF,FF
first:
INC B
RET
second:
INC C
RET
@1:4011
DB D3
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015A");
    a.expect(2, "4000", "table");
    a.expect(2, "first", "401A");
    CHECK_EQ(int(a.at(2, "first").address), 0x4016);
    CHECK(a.exact());
    CHECK(a.table(2, "table", 3));
    CHECK(a.analysis.tables.size() == 1 && a.analysis.tables[0].plain && a.analysis.tables[0].target_bank == -1);
    CHECK(a.open({}));

    Analysed b(kStart + R"(
LD A,03
LD (2000),A
LDH A,(90)
ADD A,A
LD E,A
LD D,00
LD HL,table
ADD HL,DE
LD A,(HL+)
LD H,(HL)
LD L,A
JP HL
table:
DW 4000,4010
DB 00,00
@3:4000
INC B
RET
@3:4010
INC C
RET
)", 4, 0x19);
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "table");
    b.expect(3, "4000", "4002");
    b.expect(3, "4010", "4012");
    CHECK(b.exact());
    CHECK(b.table(0, "table", 2));
    CHECK(b.analysis.tables.size() == 1 && b.analysis.tables[0].target_bank == 3);
}

// What ends a table. `entries` of the ones in `table` are good; what the others lead to must not be code.
static void ends(const char* what, const std::string& table, unsigned entries, const std::string& also = "") {
    const int before = nue_test::failures();
    Analysed a(kStart + also + "LD A,(C000)\nADD A,A\nLD E,A\nLD D,00\nLD HL,table\nADD HL,DE\n" + kGo + "table:\n" + table + "bad:\nJR NZ,worse\nRET\nworse:\nDB 04,D3\nstrange:\nDB 0C,DB\n" + kTargets);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "table");
    a.expect(0, "one", entries > 2 ? "end" : "three");
    CHECK(a.exact());
    CHECK(a.table(0, "table", entries));
    if (nue_test::failures() != before) std::printf("  %s\n", what);
}

TEST_CASE(ends_of_tables) {
    ends("an address in the header", "DW one,two,0134,three\n", 2);
    ends("the end of all addresses", "DW one,two,FFFF,three\n", 2);
    ends("nothing", "DW one,two,0000,three\n", 2);
    ends("memory", "DW one,two,C000,three\n", 2);
    ends("itself", "DW one,two,table,three\n", 2);
    ends("no code", "DW one,two,strange,three\n", 2);
    ends("code that leads to none", "DW one,two,bad,three\n", 2);          // seen only when it is followed: what was found on the way goes again
    ends("another object, that somebody loads", "DW one,two\nother:\nDW three,three\n", 2, "LD BC,other\n");
    ends("a number twice", "DW one,two,three,one,two\nDB FF,FF\n", 5);
}

// A row of JP n16, entered by a number times three.
TEST_CASE(row_of_jumps) {
    Analysed a(kStart + R"(
LDH A,(90)
LD C,A
ADD A,A
ADD A,C
LD C,A
LD B,00
LD HL,row
ADD HL,BC
JP HL
DB D3
row:
JP one
JP two
JP three
DB D3
)" + kTargets);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015D");
    a.expect(0, "row", "0167");
    a.expect(0, "one", "end");
    CHECK_EQ(int(a.at(0, "row").address), 0x015E);
    CHECK(a.exact());
    CHECK(a.open({}));

    // Two side by side are a condition, not a table.
    Analysed b(kStart + "JR Z,over\nJP one\nover:\nJP two\nDB D3\n" + kTargets);
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "0158");
    b.expect(0, "one", "three");
    CHECK(b.exact());
}

// A pointer goes through a list of addresses. After the second round nobody knows where in its page it is: that is an address with something added, like a table's, but no instruction ever named the page.
TEST_CASE(pointer_that_moves) {
    Analysed a(kStart + R"(
LD HL,list
loop:
LD E,(HL)
INC HL
LD D,(HL)
INC HL
PUSH HL
LD HL,back
PUSH HL
PUSH DE
RET
back:
POP HL
JR loop
wrong:
INC L
RET
@0:0300
DW wrong,wrong
@0:0310
list:
DW one,two
DB FF,FF
)" + kTargets);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "wrong");
    a.expect(0, "one", "three");
    CHECK(a.exact());
    CHECK(a.analysis.tables.empty());
}

TEST_MAIN_BEGIN
RUN(shapes);
RUN(banks);
RUN(ends_of_tables);
RUN(row_of_jumps);
RUN(pointer_that_moves);
TEST_MAIN_END
