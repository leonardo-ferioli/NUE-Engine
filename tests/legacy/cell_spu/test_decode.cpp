// The table of instructions: every word that is one goes to its fields and back, every word that is none is illegal, and known words are what the assembler makes of them.
#include "nue_test.h"
#include "reference_cases.hpp"

#include <iterator>
#include <set>
#include <string>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;
using isa::Op;

namespace {
// The opcodes as the instruction set document lists them, written down again and apart from ops.inc: mnemonic and the word with all operands 0.
struct Known { const char* name; uint32_t word; };
const Known kKnown[] = {
    {"stop", 0x00000000}, {"lnop", 0x00200000}, {"sync", 0x00400000}, {"dsync", 0x00600000}, {"mfspr", 0x01800000}, {"rdch", 0x01A00000}, {"rchcnt", 0x01E00000}, {"sf", 0x08000000}, {"or", 0x08200000},
    {"bg", 0x08400000}, {"sfh", 0x09000000}, {"nor", 0x09200000}, {"absdb", 0x0A600000}, {"rot", 0x0B000000}, {"rotm", 0x0B200000}, {"rotma", 0x0B400000}, {"shl", 0x0B600000}, {"roth", 0x0B800000},
    {"rothm", 0x0BA00000}, {"rotmah", 0x0BC00000}, {"shlh", 0x0BE00000}, {"roti", 0x0F000000}, {"rotmi", 0x0F200000}, {"rotmai", 0x0F400000}, {"shli", 0x0F600000}, {"rothi", 0x0F800000}, {"rothmi", 0x0FA00000},
    {"rotmahi", 0x0FC00000}, {"shlhi", 0x0FE00000}, {"a", 0x18000000}, {"and", 0x18200000}, {"cg", 0x18400000}, {"ah", 0x19000000}, {"nand", 0x19200000}, {"avgb", 0x1A600000}, {"mtspr", 0x21800000},
    {"wrch", 0x21A00000}, {"biz", 0x25000000}, {"binz", 0x25200000}, {"bihz", 0x25400000}, {"bihnz", 0x25600000}, {"stopd", 0x28000000}, {"stqx", 0x28800000}, {"bi", 0x35000000}, {"bisl", 0x35200000},
    {"iret", 0x35400000}, {"bisled", 0x35600000}, {"hbr", 0x35800000}, {"gb", 0x36000000}, {"gbh", 0x36200000}, {"gbb", 0x36400000}, {"fsm", 0x36800000}, {"fsmh", 0x36A00000}, {"fsmb", 0x36C00000},
    {"frest", 0x37000000}, {"frsqest", 0x37200000}, {"lqx", 0x38800000}, {"rotqbybi", 0x39800000}, {"rotqmbybi", 0x39A00000}, {"shlqbybi", 0x39E00000}, {"cbx", 0x3A800000}, {"chx", 0x3AA00000},
    {"cwx", 0x3AC00000}, {"cdx", 0x3AE00000}, {"rotqbi", 0x3B000000}, {"rotqmbi", 0x3B200000}, {"shlqbi", 0x3B600000}, {"rotqby", 0x3B800000}, {"rotqmby", 0x3BA00000}, {"shlqby", 0x3BE00000},
    {"orx", 0x3E000000}, {"cbd", 0x3E800000}, {"chd", 0x3EA00000}, {"cwd", 0x3EC00000}, {"cdd", 0x3EE00000}, {"rotqbii", 0x3F000000}, {"rotqmbii", 0x3F200000}, {"shlqbii", 0x3F600000}, {"rotqbyi", 0x3F800000},
    {"rotqmbyi", 0x3FA00000}, {"shlqbyi", 0x3FE00000}, {"nop", 0x40200000}, {"cgt", 0x48000000}, {"xor", 0x48200000}, {"cgth", 0x49000000}, {"eqv", 0x49200000}, {"cgtb", 0x4A000000}, {"sumb", 0x4A600000},
    {"hgt", 0x4B000000}, {"clz", 0x54A00000}, {"xswd", 0x54C00000}, {"xshw", 0x55C00000}, {"cntb", 0x56800000}, {"xsbh", 0x56C00000}, {"clgt", 0x58000000}, {"andc", 0x58200000}, {"fcgt", 0x58400000},
    {"fa", 0x58800000}, {"fs", 0x58A00000}, {"fm", 0x58C00000}, {"clgth", 0x59000000}, {"orc", 0x59200000}, {"fcmgt", 0x59400000}, {"dfa", 0x59800000}, {"dfs", 0x59A00000}, {"dfm", 0x59C00000},
    {"clgtb", 0x5A000000}, {"hlgt", 0x5B000000}, {"addx", 0x68000000}, {"sfx", 0x68200000}, {"cgx", 0x68400000}, {"bgx", 0x68600000}, {"mpyhha", 0x68C00000}, {"mpyhhau", 0x69C00000}, {"dfma", 0x6B800000},
    {"dfms", 0x6BA00000}, {"dfnms", 0x6BC00000}, {"dfnma", 0x6BE00000}, {"fscrrd", 0x73000000}, {"fesd", 0x77000000}, {"frds", 0x77200000}, {"fscrwr", 0x77400000}, {"ceq", 0x78000000}, {"fceq", 0x78400000},
    {"mpy", 0x78800000}, {"mpyh", 0x78A00000}, {"mpyhh", 0x78C00000}, {"mpys", 0x78E00000}, {"ceqh", 0x79000000}, {"fcmeq", 0x79400000}, {"mpyu", 0x79800000}, {"mpyhhu", 0x79C00000}, {"ceqb", 0x7A000000},
    {"fi", 0x7A800000}, {"heq", 0x7B000000}, {"cflts", 0x76000000}, {"cfltu", 0x76400000}, {"csflt", 0x76800000}, {"cuflt", 0x76C00000}, {"brz", 0x20000000}, {"stqa", 0x20800000}, {"brnz", 0x21000000},
    {"brhz", 0x22000000}, {"brhnz", 0x23000000}, {"stqr", 0x23800000}, {"bra", 0x30000000}, {"lqa", 0x30800000}, {"brasl", 0x31000000}, {"br", 0x32000000}, {"fsmbi", 0x32800000}, {"brsl", 0x33000000},
    {"lqr", 0x33800000}, {"il", 0x40800000}, {"ilhu", 0x41000000}, {"ilh", 0x41800000}, {"iohl", 0x60800000}, {"ori", 0x04000000}, {"orhi", 0x05000000}, {"orbi", 0x06000000}, {"sfi", 0x0C000000},
    {"sfhi", 0x0D000000}, {"andi", 0x14000000}, {"andhi", 0x15000000}, {"andbi", 0x16000000}, {"ai", 0x1C000000}, {"ahi", 0x1D000000}, {"stqd", 0x24000000}, {"lqd", 0x34000000}, {"xori", 0x44000000},
    {"xorhi", 0x45000000}, {"xorbi", 0x46000000}, {"cgti", 0x4C000000}, {"cgthi", 0x4D000000}, {"cgtbi", 0x4E000000}, {"hgti", 0x4F000000}, {"clgti", 0x5C000000}, {"clgthi", 0x5D000000}, {"clgtbi", 0x5E000000},
    {"hlgti", 0x5F000000}, {"mpyi", 0x74000000}, {"mpyui", 0x75000000}, {"ceqi", 0x7C000000}, {"ceqhi", 0x7D000000}, {"ceqbi", 0x7E000000}, {"heqi", 0x7F000000}, {"hbra", 0x10000000}, {"hbrr", 0x12000000},
    {"ila", 0x42000000}, {"selb", 0x80000000}, {"shufb", 0xB0000000}, {"mpya", 0xC0000000}, {"fnms", 0xD0000000}, {"fma", 0xE0000000}, {"fms", 0xF0000000}};

std::string shown(uint32_t word, uint32_t pc = 0x100) { return isa::text(isa::decode(word), pc); }
}  // namespace

TEST_CASE(opcodes) {
    CHECK_EQ(std::size(kKnown), isa::kOps - 1);
    std::set<std::string> names;
    for (const Known& k : kKnown) {
        const isa::Insn n = isa::decode(k.word);
        CHECK_STR(isa::info(n.op).name, k.name);
        CHECK_EQ(isa::encode(n), k.word);
        CHECK(names.insert(k.name).second);
    }
}

// Each of the 2048 values of the first 11 bits belongs to one instruction or to none.
TEST_CASE(the_whole_table) {
    Random random;
    size_t used = 0;
    for (uint32_t top = 0; top < 2048; ++top) {
        const Op op = isa::decode(top << 21).op;
        const Known* owner = nullptr;
        for (const Known& k : kKnown) {
            const isa::Format f = isa::info(isa::decode(k.word).op).format;
            const uint32_t bits = f == isa::Format::RRR ? 4 : f == isa::Format::RI18 || f == isa::Format::HB ? 7 : f == isa::Format::RI10 ? 8 : f == isa::Format::RI16 ? 9 : f == isa::Format::RI8 ? 10 : 11;
            if (k.word >> 21 >> (11 - bits) == top >> (11 - bits)) { CHECK(!owner); owner = &k; }
        }
        CHECK_STR(isa::info(op).name, owner ? owner->name : "");
        used += owner != nullptr;
        for (int k = 0; k < 64; ++k) {                                  // whatever the other bits are
            const uint32_t word = top << 21 | (random.word() & 0x1FFFFF);
            const isa::Insn n = isa::decode(word);
            CHECK(n.op == op && n.word == word);
            if (op != Op::illegal) CHECK_EQ(isa::encode(n), word);
        }
    }
    CHECK_EQ(used, size_t(1259));
}

TEST_CASE(not_on_this_console) {                                        // dfceq dfcmeq dfcgt dfcmgt dftsv
    for (const uint32_t opcode : {0x3C3u, 0x3CBu, 0x2C3u, 0x2CBu, 0x3BFu}) {
        CHECK(isa::decode(opcode << 21 | 5 << 14 | 4 << 7 | 3).op == Op::illegal);
        CHECK(shown(opcode << 21).starts_with(".long "));
    }
    CHECK_EQ(isa::encode(isa::Insn{}), 0u);
}

TEST_CASE(fields_and_text) {
    struct Line { uint32_t word; const char* text; };
    const Line lines[] = {
        {0x18014183, "a $3, $3, $5"}, {0x1C044183, "ai $3, $3, 17"}, {0x1CFC0081, "ai $1, $1, -16"}, {0x24004080, "stqd $0, 16($1)"}, {0x24FF8081, "stqd $1, -32($1)"},
        {0x34004080, "lqd $0, 16($1)"}, {0x35000000, "bi $0"}, {0x35040100, "bie $2"}, {0x35080100, "bid $2"}, {0x35200284, "bisl $4, $5"}, {0x35640284, "bislede $4, $5"},
        {0x35400000, "iret"}, {0x33000080, "brsl $0, 0x00104"}, {0x327FFF80, "br 0x000FC"}, {0x21000103, "brnz $3, 0x00108"}, {0x30000100, "bra 0x00008"},
        {0x31004000, "brasl $0, 0x00200"}, {0x42002182, "ila $2, 0x43"}, {0x40FFFF83, "il $3, -1"}, {0x41000083, "ilhu $3, 0x1"}, {0x32C00083, "fsmbi $3, 0x8001"},
        {0x0F3EC203, "rotmi $3, $4, -5"}, {0x0F614203, "shli $3, $4, 5"}, {0x3FFFC203, "shlqbyi $3, $4, 127"}, {0x3EC10203, "cwd $3, 4($4)"}, {0x3E9FC203, "cbd $3, -1($4)"},
        {0x80C1C288, "selb $6, $5, $7, $8"}, {0xB0C141C6, "shufb $6, $3, $5, $70"}, {0x76A6C203, "csflt $3, $4, 0"}, {0x76C70203, "cuflt $3, $4, 127"},
        {0x7667C203, "cfltu $3, $4, 14"}, {0x762B4203, "cflts $3, $4, 0"}, {0x01A00E83, "rdch $3, $ch29"}, {0x01E00003, "rchcnt $3, $ch0"}, {0x21A00E03, "wrch $ch28, $3"},
        {0x00000102, "stop 0x102"}, {0x40200000, "nop"}, {0x00200000, "lnop"}, {0x00400000, "sync"}, {0x33800103, "lqr $3, 0x00108"}, {0x30804003, "lqa $3, 0x00200"},
        {0x7F000200, "heqi $4, 0"}, {0x4B014200, "hgt $4, $5"}, {0x37000203, "frest $3, $4"}, {0x6B814203, "dfma $3, $4, $5"}, {0x73000003, "fscrrd $3"},
        {0x77400180, "fscrwr $3"}, {0x25080203, "bizd $3, $4"}, {0x12000402, "hbrr 0x00108, 0x00120"}, {0x1180407F, "hbra 0x000FC, 0x00200"}, {0x35800202, "hbr 0x00108, $4"},
        {0x35900202, "hbrp 0x00108, $4"}};
    for (const Line& l : lines) {
        const std::string s = shown(l.word);
        CHECK_STR(s.c_str(), l.text);
    }

    const isa::Insn n = isa::decode(0x80C1C288);                        // four operands: the result comes first, the third operand last
    CHECK(n.op == Op::selb && n.rt == 6 && n.ra == 5 && n.rb == 7 && n.rc == 8);
    CHECK_EQ(isa::target(isa::decode(0x327FFF80), 0), 0x3FFFCu);        // round the end
}

// Operands in the assembler's order, and what does not fit.
TEST_CASE(assembling) {
    CHECK_EQ(isa::encode(Op::stqd, {0, 16, 1}).value_or(0), 0x24004080u);
    CHECK_EQ(isa::encode(Op::bi, {2}, isa::kEnable).value_or(0), 0x35040100u);
    CHECK_EQ(isa::encode(Op::bi, {2}, isa::kDisable).value_or(0), 0x35080100u);
    CHECK_EQ(isa::encode(Op::rotmi, {3, 4, -5}).value_or(0), 0x0F3EC203u);
    CHECK_EQ(isa::encode(Op::cflts, {3, 4, 0}).value_or(0), 0x762B4203u);
    CHECK_EQ(isa::encode(Op::stop, {0x3FFF}).value_or(0), 0x00003FFFu);
    CHECK_EQ(isa::encode(Op::nop, {}).value_or(0), 0x40200000u);
    CHECK_EQ(isa::encode(Op::hbrr, {8, 0x20}).value_or(0), 0x12000402u);

    CHECK(!isa::encode(Op::ai, {3, 3, 512}));
    CHECK(!isa::encode(Op::ai, {3, 3}));
    CHECK(!isa::encode(Op::ai, {3, 3, 1, 1}));
    CHECK(!isa::encode(Op::a, {3, 3, 128}));
    CHECK(!isa::encode(Op::lqd, {3, 8, 1}));                            // not a whole quadword
    CHECK(!isa::encode(Op::br, {2}));
    CHECK(!isa::encode(Op::br, {0x20000}));
    CHECK(!isa::encode(Op::ila, {3, 0x40000}));
    CHECK(!isa::encode(Op::stop, {0x4000}));
    CHECK(!isa::encode(Op::cwd, {3, 64, 4}));
    CHECK(!isa::encode(Op::cflts, {3, 4, 174}));
    CHECK(!isa::encode(Op::hbrr, {1024, 0}));
    CHECK(!isa::encode(Op::a, {3, 3, 3}, isa::kEnable));
    CHECK(!isa::encode(Op::illegal, {}));
}

// What the table says an instruction reads and writes is what it does: the interpreter's part of it is tested there, here what the others rely on.
TEST_CASE(uses) {
    using namespace isa;
    CHECK_EQ(info(Op::addx).uses, kReadsA | kReadsB | kReadsT | kWritesT);
    CHECK_EQ(info(Op::shufb).uses, kReadsA | kReadsB | kReadsC | kWritesT);
    CHECK_EQ(info(Op::stqx).uses, kReadsA | kReadsB | kReadsT | kStores);
    CHECK_EQ(info(Op::lqr).uses, kWritesT | kLoads);
    CHECK_EQ(info(Op::brsl).uses, kWritesT | kBranches | kAlways | kLinks);
    CHECK_EQ(info(Op::bisled).uses, kWritesT | kReadsA | kBranches | kIndirect | kLinks);
    CHECK_EQ(info(Op::binz).uses, kReadsT | kReadsA | kBranches | kIndirect);
    CHECK_EQ(info(Op::dfma).uses, kReadsA | kReadsB | kReadsT | kWritesT | kFpscr);
    CHECK_EQ(info(Op::wrch).uses, kReadsT);
    CHECK_EQ(info(Op::hbrr).uses, 0);
    CHECK_EQ(info(Op::iohl).uses, kReadsT | kWritesT);
}

TEST_MAIN_BEGIN
RUN(opcodes);
RUN(the_whole_table);
RUN(not_on_this_console);
RUN(fields_and_text);
RUN(assembling);
RUN(uses);
TEST_MAIN_END
