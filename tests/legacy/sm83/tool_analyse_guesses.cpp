// What is found by putting two places together, what is taken back when a guess was wrong, and what the configuration and its files say.
#include "analyse/graph.hpp"
#include "analyse_support.hpp"

#include <initializer_list>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static const std::string kStart = "@0:0100\nJP main\n@0:0150\nmain:\n";

// A program that keeps the address of what comes next in memory: stored by a routine, by the program itself, and byte by byte; and an address that is stored where nobody jumps through.
TEST_CASE(address_in_memory) {
    Analysed a(kStart + R"(
LD HL,first
CALL set
loop:
CALL run
JR loop
set:
LD A,L
LD (C100),A
LD A,H
LD (C101),A
RET
run:
LD HL,C100
LD A,(HL+)
LD H,(HL)
LD L,A
JP HL
first:
LD HL,C100
LD DE,second
LD (HL),E
INC HL
LD (HL),D
RET
second:
LD HL,third
JP set
third:
LD HL,data
LD A,L
LD (C102),A
LD A,H
LD (C103),A
RET
data:
INC B
RET
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "data");
    CHECK(a.exact());
    CHECK(a.open({}));
    CHECK(a.found(0, "second", Found::pointer) && a.found(0, "third", Found::pointer));
}

// Through a JP that the program writes into memory. In the window the bank is the one that was there when the address was stored.
TEST_CASE(jump_in_memory) {
    Analysed a(kStart + R"(
LD A,C3
LD (C200),A
LD A,03
LD (2000),A
LD HL,C201
LD (HL),10
INC L
LD (HL),40
LD A,02
LD (2000),A
CALL C200
CALL C300
stop:
JR stop
@3:4010
INC B
RET
@2:4010
DB D3
)", 4, 0x19);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "016F");
    a.expect(3, "4010", "4012");
    CHECK(a.exact());
    CHECK(a.open({{0, "016A"}}));
    CHECK(a.found(3, "4010", Found::pointer));
}

// Data behind a call that does return, as far as anybody can see: it goes away with what it led to. What is certain stays.
TEST_CASE(missing_opcodes) {
    Analysed a(kStart + R"(
CALL routine
DB 01,02,03,04,05,D3
INC B
RET
routine:
LDH A,(90)
AND A,A
JR Z,odd
RET
odd:
INC C
DB D3
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0153");
    a.expect(0, "routine", "0162");
    CHECK_EQ(int(a.at(0, "routine").address), 0x015B);
    CHECK(a.exact());
    CHECK(a.open({{0, "odd"}}));                                   // one side of the condition has no code

    // From 0100 for sure: what is there is no program, but nothing is thrown away.
    Analysed b(kStart + "INC B\nINC C\nDB D3\n");
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "0152");
    CHECK(b.exact());
    CHECK(b.open({{0, "0151"}}));
    CHECK(b.problem(0, "0100", "only 3 instructions"));
}

// The opcode of LD BC,n16 swallows the instruction behind it: a program that wants to skip two bytes puts it there. Both are code, and they meet again.
TEST_CASE(one_inside_of_the_other) {
    Analysed a(kStart + R"(
JR Z,two
LD A,01
DB 01
two:
LD A,02
LD B,A
JR NC,three
LD A,03
DB FE
three:
INC A
RET
)");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "015F");
    a.expect(0, "two", "0157");
    a.expect(0, "three", "015E");
    CHECK_EQ(int(a.at(0, "two").address), 0x0155);
    CHECK_EQ(int(a.at(0, "three").address), 0x015D);
    CHECK(a.exact());
    CHECK(a.open({}));
}

// Interrupts are wanted when there is something for them.
TEST_CASE(vectors) {
    Analysed a(R"(
@0:0040
PUSH AF
LDH A,(90)
INC A
INC A
LDH (90),A
POP AF
RETI
@0:0050
DB FF,FF,FF,FF,FF,FF,FF,FF
@0:0058
DB 3E,DD,DD
@0:0060
JP serial
@0:0068
serial:
RETI
)" + kStart + "stop:\nJR stop\n");
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0152");
    a.expect(0, "0040", "0049");
    a.expect(0, "0060", "0063");
    a.expect(0, "serial", "0069");
    CHECK(a.exact());                                              // 0048 is the last instruction of the handler at 0040, and 0050 and 0058 are none
    CHECK(a.open({}));
}

TEST_CASE(entries) {
    Analysed a(kStart + R"(
stop:
JR stop
known:
INC B
RET
seen:
INC C
RET
bytes:
DB D3,04,C9
@2:4000
INC D
RET
)");
    a.config.entries.push_back({a.at(0, "known"), "Known", EntryFrom::configured});
    a.config.entries.push_back({a.at(2, "4000"), "", EntryFrom::configured});
    a.config.entries.push_back({a.at(0, "seen"), "", EntryFrom::trace});
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "bytes");
    a.expect(2, "4000", "4002");
    CHECK(a.exact());
    CHECK(a.found(0, "known", Found::configured) && a.found(2, "4000", Found::configured) && a.found(0, "seen", Found::trace));
    CHECK(a.analysis.names.size() == 1 && a.analysis.names.begin()->first == a.at(0, "known") && a.analysis.names.begin()->second == "Known");
    CHECK_EQ(a.problems_but_length(), 0u);

    a.config.entries.push_back({a.at(0, "bytes"), "", EntryFrom::configured});
    a.config.entries.push_back({at(9, 0x4000), "", EntryFrom::trace});
    a.config.data.push_back({a.at(2, "4001"), 1});
    a.config.entries.push_back({a.at(2, "4001"), "", EntryFrom::configured});
    a.look();
    CHECK_EQ(a.problems_but_length(), 3u);
    CHECK(a.problem(0, "bytes", "no instruction"));
    CHECK(a.problem(9, "4000", "outside of the ROM"));
    CHECK(a.problem(2, "4001", "data"));
    CHECK(a.code(2, "4000") && !a.code(2, "4001") && a.code(0, "seen"));
}

// A symbol file names routines, places inside of them, and data. What does not look like code is no error.
TEST_CASE(symbols) {
    Analysed a(kStart + R"(
LD B,05
loop:
DEC B
JR NZ,loop
stop:
JR stop
hidden:
INC C
JR Z,over
RET
over:
INC C
JR hidden
picture:
DB FF,FF,00,00,FF,FF
text:
DB 48,41,4C,D3,4F
later:
JR Z,far
RET
far:
INC D
DB DD
empty:
DB 00,00,00,00,00,00,00,00,00
)");
    for (const char* name : {"main", "loop", "hidden", "over", "picture", "text", "later", "empty"}) a.config.entries.push_back({a.at(0, name), name, EntryFrom::symbol});
    a.config.entries.push_back({at(7, 0x4000), "Elsewhere", EntryFrom::symbol});
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "picture");
    CHECK(a.exact());                                              // `later` looks like code until its other side is followed: then all of it goes
    CHECK(a.found(0, "hidden", Found::symbol) && a.found(0, "loop", Found::jump));
    CHECK_EQ(a.analysis.names.size(), size_t(9));
    CHECK_EQ(a.problems_but_length(), 0u);
}

TEST_CASE(data_and_arguments) {
    Analysed a(kStart + R"(
CALL take
DB 04,0C
INC D
JR over
filler:
DB 14,14
over:
CALL take
DB 04,0C
stop:
JR stop
take:
POP HL
LDH A,(90)
LD C,A
LD B,00
ADD HL,BC
JP HL
)");
    a.look();
    CHECK(a.code(0, "take") && !a.code(0, "0153") && !a.code(0, "0155"));          // a number of bytes that comes out of memory
    CHECK(a.open({{0, "0150"}}));
    a.config.inline_arguments.push_back({a.at(0, "take"), 2});
    a.config.data.push_back({a.at(0, "filler"), 2});
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "0153");
    a.expect(0, "0155", "filler");
    a.expect(0, "over", "015D");
    a.expect(0, "stop", "0169");
    CHECK_EQ(int(a.at(0, "over").address), 0x015A);
    CHECK(a.exact());
    CHECK(a.open({}));

    // Control that runs into what is called data ends there, and that is no error.
    Analysed b(kStart + "INC B\nINC C\nINC D\nRET\n");
    b.config.data.push_back({b.at(0, "0152"), 0x10});
    b.look();
    b.expect(0, "0100", "0103");
    b.expect(0, "main", "0152");
    CHECK(b.exact());
    CHECK_EQ(b.problems_but_length(), 0u);
}

TEST_CASE(tables) {
    const std::string source = kStart + R"(
LDH A,(90)
SWAP A
LD HL,0170
LD L,A
LD A,(HL)
LD L,A
JP HL
table:
DW one,two,4000,three
one:
INC B
RET
two:
INC C
RET
three:
INC D
RET
rest:
DB D3
@3:4000
INC E
RET
)";
    Analysed a(source);
    a.config.tables.push_back({a.at(0, "table"), 4, 3});
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "table");
    a.expect(0, "one", "rest");
    a.expect(3, "4000", "4002");
    CHECK(a.exact());
    CHECK(a.table(0, "table", 4));
    CHECK(a.found(3, "4000", Found::table));
    CHECK(a.open({{0, "015A"}}));
    CHECK_EQ(a.problems_but_length(), 0u);

    // One entry too many, a table outside of the ROM, and one that goes over the end of its bank.
    Analysed b(source);
    b.config.tables.push_back({b.at(0, "table"), 6, 3});
    b.config.tables.push_back({at(12, 0x4000), 2, -1});
    b.config.tables.push_back({at(3, 0x7FFE), 2, -1});
    b.look();
    CHECK(b.problem(0, "table", "entry 4 of a table"));
    CHECK(b.problem(0, "table", "entry 5 of a table"));
    CHECK(b.problem(12, "4000", "outside of the ROM"));
    CHECK(b.problem(3, "7FFE", "outside of the ROM"));
}

// Code in memory: what it calls and jumps to is code, but for an operand that the program writes. A call to memory that the configuration describes is settled.
TEST_CASE(code_in_memory) {
    Analysed a(kStart + R"(
CALL FF80
CALL C000
stop:
JR stop
wanted:
INC B
RET
called:
INC C
RET
patched:
INC D
RET
)");
    const auto low = [&](const char* label) { return uint8_t(a.at(0, label).address); };
    RamCode code;
    code.address = 0xFF80;
    code.bytes = {0xCD, low("called"), 0x01, 0x20, 0xFB, 0xC2, low("patched"), 0x01, 0x18, 0x01, 0xD3, 0xC3, low("wanted"), 0x01};
    code.changes = {6};
    a.config.ram_code.push_back(code);
    a.look();
    a.expect(0, "0100", "0103");
    a.expect(0, "main", "patched");
    CHECK(a.exact());
    CHECK(a.open({{0, "0153"}}));
    CHECK_EQ(a.problems_but_length(), 0u);

    code.bytes = {0xD3};
    a.config.ram_code = {code};
    a.look();
    CHECK_EQ(a.problems_but_length(), 1u);
    CHECK(a.problems.list()[0].text.find("block of code") != std::string::npos);
}

// ---- the graph by itself
static isa::Instruction made(const Location& where, uint8_t a, uint8_t b = 0, uint8_t c = 0) {
    const uint8_t bytes[3] = {a, b, c};
    return isa::decode(where.address, bytes);
}

TEST_CASE(graph) {
    std::vector<uint8_t> rom(0x8000);
    const RomView view(rom);
    const auto line = [](Graph& g, uint16_t from, std::initializer_list<uint16_t> places) {          // one INC B behind the other
        Location before = at(0, from);
        for (const uint16_t p : places) {
            g.decode(before, made(before, 0x04), at(0, from));
            g.link(before, {at(0, p), Found::jump, Strength::sure, true});
            before = at(0, p);
        }
    };
    for (const bool firm : {false, true}) {
        // 0200 -> 0201 -> 0202: JR NZ,0300, on to 0204 -> 0205 (nothing). 0300 -> 0301.
        Graph g(view);
        g.root(at(0, 0x0200), Found::symbol, firm ? Level::firm : Level::weak);
        line(g, 0x0200, {0x0201, 0x0202});
        g.decode(at(0, 0x0202), made(at(0, 0x0202), 0x20, 0xFC), at(0, 0x0200));
        g.link(at(0, 0x0202), {at(0, 0x0300), Found::jump, Strength::sure, false});
        line(g, 0x0300, {0x0301});
        g.decode(at(0, 0x0301), made(at(0, 0x0301), 0xC9), at(0, 0x0300));
        g.link(at(0, 0x0202), {at(0, 0x0204), Found::jump, Strength::sure, true});
        g.decode(at(0, 0x0204), made(at(0, 0x0204), 0x04), at(0, 0x0200));
        g.link(at(0, 0x0204), {at(0, 0x0205), Found::jump, Strength::sure, true});
        CHECK(g.covered(at(0, 0x0203)) && !g.covered(at(0, 0x0205)));
        CHECK(g.find(at(0, 0x0301))->level == (firm ? Level::firm : Level::weak));
        g.reject(at(0, 0x0205));
        CHECK(g.sweep());
        CHECK(!g.sweep());
        CHECK(!g.decoded(at(0, 0x0204)) && !g.find(at(0, 0x0205)));
        CHECK_EQ(g.decoded(at(0, 0x0202)), firm);                  // a guess goes with everything; code that is certain loses the one side
        CHECK_EQ(g.decoded(at(0, 0x0301)), firm);
        CHECK_EQ(g.roots().size(), size_t(firm));
        CHECK_EQ(g.covered(at(0, 0x0203)), firm);
        CHECK_EQ(g.ran_into().size(), size_t(firm));
        if (firm) CHECK(!g.link(at(0, 0x0202), {at(0, 0x0204), Found::jump, Strength::sure, true}));         // it does not come back
    }
    // A call that does not return keeps its place, and what is behind it goes, with what only that reached.
    Graph g(view);
    g.root(at(0, 0x0200), Found::entry, Level::given);
    g.decode(at(0, 0x0200), made(at(0, 0x0200), 0xCD, 0x00, 0x03), at(0, 0x0200));
    g.link(at(0, 0x0200), {at(0, 0x0300), Found::call, Strength::sure, false});
    g.decode(at(0, 0x0300), made(at(0, 0x0300), 0xC9), at(0, 0x0300));
    g.link(at(0, 0x0200), {at(0, 0x0203), Found::jump, Strength::assumed, true});
    CHECK(g.find(at(0, 0x0300))->level == Level::given && g.find(at(0, 0x0203))->level == Level::firm);
    line(g, 0x0203, {0x0204});
    g.reject(at(0, 0x0204));
    g.sweep();
    CHECK(g.decoded(at(0, 0x0200)) && g.decoded(at(0, 0x0300)) && !g.find(at(0, 0x0203)));
    CHECK_EQ(g.nodes().size(), size_t(2));
    CHECK_EQ(g.take_erased().size(), size_t(2));
}

TEST_MAIN_BEGIN
RUN(address_in_memory);
RUN(jump_in_memory);
RUN(missing_opcodes);
RUN(one_inside_of_the_other);
RUN(vectors);
RUN(entries);
RUN(symbols);
RUN(data_and_arguments);
RUN(tables);
RUN(code_in_memory);
RUN(graph);
TEST_MAIN_END
