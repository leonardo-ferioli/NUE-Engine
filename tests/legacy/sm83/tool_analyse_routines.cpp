// Routines that do something with the bank, with what is behind the CALL or with the stack: what a caller has to know about them is found by running them with unknowns.
#include "analyse/routine.hpp"
#include "analyse_support.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static const std::string kStart = "@0:0100\nJP main\n@0:0150\nmain:\n";

// The two ways in which programs that were compiled by GBDK call into another bank. First with address and bank behind the CALL: four bytes, the last of them unused. The routine comes back by a JP HL.
TEST_CASE(banked_call_with_arguments) {
    Analysed a(kStart + R"(
LD SP,FFFE
LD A,01
LDH (90),A
CALL banked
DW 4000
DW 0002
LD D,A
stop:
JR stop
banked:
POP HL
LDH A,(90)
PUSH AF
LD A,(HL+)
LD E,A
LD A,(HL+)
LD D,A
LD A,(HL+)
INC HL
PUSH HL
LDH (90),A
LD (2000),A
LD HL,back
PUSH HL
LD L,E
LD H,D
JP HL
back:
POP HL
POP AF
LDH (90),A
LD (2000),A
JP HL
@2:4000
LD E,05
CALL banked
DW 4100
DW 0003
RET
@3:4100
INC E
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015A");
    a.expect(0, "015E", "0180");
    a.expect(2, "4000", "4005");
    a.expect(2, "4009", "400A");
    a.expect(3, "4100", "4102");
    CHECK_EQ(int(a.at(0, "back").address), 0x0178);
    CHECK(a.exact());
    CHECK(a.open({}));
    CHECK(a.found(2, "4000", Found::far_call) && a.found(3, "4100", Found::far_call));
    CHECK(a.found(0, "015E", Found::inline_arguments) && a.found(2, "4009", Found::inline_arguments));
    CHECK(a.found(0, "back", Found::pointer));
}

// And with the bank in E and the address in HL.
TEST_CASE(banked_call_in_registers) {
    Analysed a(kStart + R"(
LD SP,FFFE
LD A,01
LDH (90),A
LD E,02
LD HL,4000
CALL banked
LD E,03
LD HL,4100
CALL banked
stop:
JR stop
banked:
LDH A,(90)
PUSH AF
LD A,E
LDH (90),A
LD (2000),A
CALL there
POP BC
LD C,A
LD A,B
LDH (90),A
LD (2000),A
LD A,C
RET
there:
JP HL
@2:4000
INC E
RET
@3:4100
INC E
RET
@3:4000
DB D3
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0180");
    a.expect(2, "4000", "4002");
    a.expect(3, "4100", "4102");
    CHECK_EQ(int(a.at(0, "there").address), 0x017F);
    CHECK(a.exact());
    CHECK(a.open({}));
}

// One caller is known and the other is not: the place is open, and it says from where.
TEST_CASE(one_caller_that_nobody_knows) {
    Analysed a(kStart + R"(
LD B,02
LD HL,4000
CALL far
LDH A,(90)
LD B,A
LD HL,4000
CALL far
stop:
JR stop
far:
LD A,B
LD (2000),A
JP HL
@2:4000
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0168");
    a.expect(2, "4000", "4001");
    CHECK(a.exact());
    CHECK_EQ(int(a.at(0, "far").address), 0x0163);
    CHECK(a.open({{0, "0167"}}));
    CHECK(a.analysis.unresolved.size() == 1 && a.analysis.unresolved[0].why.find("00:015E") != std::string::npos);
}

// Address and bank come out of a table in the ROM, by a number in A. One is asked for, and all of them are found.
TEST_CASE(records) {
    Analysed a(kStart + R"(
LD A,01
JP enter
enter:
LD C,A
ADD A,A
ADD A,C
LD C,A
LD B,00
LD HL,rows
ADD HL,BC
LD A,(HL+)
LD E,A
LD A,(HL+)
LD D,A
LD A,(HL)
LD (2000),A
LD H,D
LD L,E
JP HL
rows:
DW 4000
DB 01
DW 4000
DB 02
DW 4010
DB 03
DB FF,FF,FF
@1:4000
INC B
RET
@2:4000
INC C
RET
@3:4010
INC D
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "rows");
    a.expect(1, "4000", "4002");
    a.expect(2, "4000", "4002");
    a.expect(3, "4010", "4012");
    CHECK(a.exact());
    CHECK(a.table(0, "rows", 3));
    CHECK(a.analysis.tables.size() == 1 && !a.analysis.tables[0].plain);
    CHECK(a.open({}));

    // The same with a number that nobody knows.
    Analysed b(kStart + R"(
LDH A,(91)
CALL enter
stop:
JR stop
enter:
LD C,A
ADD A,A
ADD A,C
LD C,A
LD B,00
LD HL,rows
ADD HL,BC
LD E,(HL)
INC HL
LD D,(HL)
INC HL
LD A,(HL)
LD (2000),A
PUSH DE
RET
rows:
DW 4000
DB 01
DW 4000
DB 02
DB 00,00,00
@1:4000
INC B
RET
@2:4000
INC C
RET
)", 4, 0x19);
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "rows");
    b.expect(1, "4000", "4002");
    b.expect(2, "4000", "4002");
    CHECK(b.exact());
    CHECK(b.table(0, "rows", 2));
    CHECK(b.open({}));
}

// Bytes behind a CALL up to a zero, which the routine writes one after the other.
TEST_CASE(text_behind_a_call) {
    Analysed a(kStart + R"(
CALL print
DB 48,45,4C,4C,4F,00
INC D
CALL print
DB D3,00
stop:
JR stop
print:
POP HL
more:
LD A,(HL+)
AND A,A
JR Z,done
LDH (01),A
JR more
done:
JP HL
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0153");
    a.expect(0, "0159", "015D");
    a.expect(0, "stop", "016B");
    CHECK_EQ(int(a.at(0, "stop").address), 0x015F);
    CHECK(a.exact());
    CHECK(a.open({}));
}

// What is behind the CALL is data that decodes, and nobody returns there.
TEST_CASE(never_comes_back) {
    Analysed a(kStart + R"(
CALL over
JP C,main
CALL over
DB 3E,12,06,34,C9
over:
LDH A,(90)
AND A,A
JR NZ,asleep
DI
again:
HALT
JR again
asleep:
STOP
NOP
JP asleep
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0153");
    a.expect(0, "over", "016C");
    CHECK_EQ(int(a.at(0, "over").address), 0x015E);
    CHECK(a.exact());
    CHECK(a.open({}));

    // The routine takes the address of a text from the stack and jumps to another one, which does not go back either.
    Analysed b(kStart + R"(
CALL fatal
DB 41,42,43,C9
fatal:
POP DE
JP show
show:
LD A,(DE)
LDH (01),A
JR show
)");
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "0153");
    b.expect(0, "fatal", "0160");
    CHECK(b.exact());
    CHECK(b.open({}));
}

// Registers behind a call are those that the routine leaves.
TEST_CASE(what_a_routine_keeps) {
    Analysed a(kStart + R"(
LD B,02
LD HL,4000
LD A,01
LD (C000),A
CALL quiet
CALL loud
CALL far
stop:
JR stop
quiet:
LD A,(C000)
LD (C001),A
INC C
RET
loud:
INC B
RET
far:
LD A,B
LD (2000),A
JP HL
@2:4000
RET
@3:4000
RET
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0174");
    CHECK_EQ(int(a.at(0, "far").address), 0x016F);
    a.expect(3, "4000", "4001");
    CHECK(a.exact());
    CHECK(a.open({}));
}

// An address that is pushed by hand is where what comes next returns to.
TEST_CASE(pushed_return_addresses) {
    Analysed a(kStart + R"(
LD HL,first
PUSH HL
LD A,(C100)
LD L,A
LD A,(C101)
LD H,A
JP HL
DB D3
first:
LD DE,second
PUSH DE
JP work
DB D3
second:
CALL through
DB D3
through:
LD BC,third
PUSH BC
RET
third:
INC SP
INC SP
stop:
JR stop
work:
INC B
RET
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015D");
    a.expect(0, "first", "0165");
    a.expect(0, "second", "0169");
    a.expect(0, "through", "0175");
    CHECK(a.exact());
    CHECK(a.open({{0, "015C"}}));
}

TEST_MAIN_BEGIN
RUN(banked_call_with_arguments);
RUN(banked_call_in_registers);
RUN(one_caller_that_nobody_knows);
RUN(records);
RUN(text_behind_a_call);
RUN(never_comes_back);
RUN(what_a_routine_keeps);
RUN(pushed_return_addresses);
TEST_MAIN_END
