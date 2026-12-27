// The text assembler (src/legacy/ppc/asm) against the decoder's text(): what one writes the other reads, for every instruction of the table and for random words, on
// each processor. Then words that other assemblers gave, and lines that are no instruction.
#include "asm/assemble.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;

namespace {
constexpr Cpu kCpus[] = {Cpu::Cell, Cpu::Gekko, Cpu::Broadway, Cpu::Espresso};

uint32_t next_random() { static uint32_t s = 0x6C078965; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

// What text() does not show, so that nobody can read it back: dstt and dststt look like dst and dstst, and three entries of the table leave a bit open.
uint32_t unseen(Op op) {
    switch (op) {
        case Op::dst: case Op::dstst: return 1u << 25;
        case Op::ldbrx: case Op::stdbrx: return 1;
        case Op::mtocrf: return 0x801;
        default: return 0;
    }
}

bool there_and_back(uint32_t word, uint32_t address, const Profile& cpu) {
    const Insn i = decode(word, address, cpu);
    const std::string line = text(i);
    std::string error;
    uint32_t back = ~word;
    ++nue_test::checks();
    if (!assemble(line, address, back, &error)) {
        std::printf("  FAIL %08x: %s\n", word, error.c_str());
    } else if ((back ^ word) & ~unseen(i.op)) {
        std::printf("  FAIL %08x became %08x by way of '%s'\n", word, back, line.c_str());
    } else return true;
    ++nue_test::failures();
    return false;
}

TEST_CASE(every_instruction) {
    std::set<Op> seen;
    size_t words = 0;
    for (size_t n = 1; n < size_t(Op::count); ++n) {
        const OpInfo& o = info(Op(n));
        if (o.ext == Ext::Vmx128) continue;                                     // the Xbox 360's: no processor of this family decodes them
        for (int round = 0; round < 200; ++round) {
            uint32_t word = o.pattern;
            for (const Field f : o.operands) {
                if (f == Field::none) break;
                for (const auto& p : info(f).part) if (p.last != p.first) word |= (next_random() & ((1u << (p.last - p.first)) - 1)) << (32 - p.last);
            }
            const uint32_t m = next_random() & o.modifiers;
            if (m & (kOe | kRcAv)) word |= 1u << 10;
            if (m & (kRc | kLk)) word |= 1;
            if (m & kAa) word |= 2;
            for (const Cpu c : kCpus) {
                if (!profile(c).has(o.ext)) continue;
                seen.insert(decode(word, 0, profile(c)).op);
                there_and_back(word, next_random() & ~3u, profile(c));
                ++words;
            }
        }
    }
    std::printf("  %zu instructions, %zu words\n", seen.size(), words);
    CHECK_EQ(seen.size(), size_t(184 + 48 + 38 + 167));                         // Base, Ppc64, Paired, Altivec
    CHECK(!seen.contains(Op::invalid));
}
// Any 32 bits: most of them are no instruction, and then their text is `.long`.
TEST_CASE(random_words) {
    size_t valid = 0;
    for (const Cpu c : kCpus)
        for (int round = 0; round < 100000 && nue_test::failures() < 40; ++round) {
            const uint32_t word = next_random();
            valid += decode(word, 0, profile(c)).op != Op::invalid;
            there_and_back(word, next_random() & ~3u, profile(c));
        }
    std::printf("  %zu of 400000 random words are instructions\n", valid);
    CHECK(valid > 200000);
}

uint32_t of(const char* line, uint32_t address = 0) {
    uint32_t word = 0xBAD;
    std::string error;
    CHECK(assemble(line, address, word, &error));
    if (!error.empty()) std::printf("  %s\n", error.c_str());
    return word;
}
// Words that other tools made from the same instructions.
TEST_CASE(known_words) {
    CHECK_EQ(of("addi r3, r0, 1"), 0x38600001u);
    CHECK_EQ(of("stwu r1, -32(r1)"), 0x9421FFE0u);
    CHECK_EQ(of("mfspr r0, 8"), 0x7C0802A6u);
    CHECK_EQ(of("add. r4, r4, r3"), 0x7C841A15u);
    CHECK_EQ(of("addo. r4, r4, r3"), 0x7C841E15u);
    CHECK_EQ(of("rlwinm r5, r5, 31, 1, 31"), 0x54A5F87Eu);
    CHECK_EQ(of("bl 0x80003100", 0x80003110), 0x4BFFFFF1u);
    CHECK_EQ(of("ba 0x1000038", 0x100002C), 0x4900003Au);
    CHECK_EQ(of("bc 20, 0, 0x10c", 0x100), 0x4280000Cu);
    CHECK_EQ(of("bclr 20, 0"), 0x4E800020u);
    CHECK_EQ(of("bcctrl 20, 0"), 0x4E800421u);
    CHECK_EQ(of("cmpi cr2, 0, r3, -1"), 0x2D03FFFFu);
    CHECK_EQ(of("crand 10, 8, 9"), 0x4D484A02u);
    CHECK_EQ(of("fmadd f4, f1, f3, f2"), 0xFC8110FAu);
    CHECK_EQ(of("fctiwz f2, f1"), 0xFC40081Eu);
    CHECK_EQ(of("mftb r3, 268"), 0x7C6C42E6u);
    CHECK_EQ(of("ps_add f1, f3, f5"), 0x1023282Au);
    CHECK_EQ(of("vaddfp v0, v0, v1"), 0x1000080Au);
    CHECK_EQ(of("ld r3, 40(r1)"), 0xE8610028u);
    CHECK_EQ(of("sradi r4, r4, 63"), 0x7C84FE76u);
    CHECK_EQ(of(".long 0xdeadbeef"), 0xDEADBEEFu);
    CHECK_EQ(of("  sync   0  "), 0x7C0004ACu);
}
// A line that is no instruction gives a text and leaves the word alone.
TEST_CASE(refused) {
    const struct { const char* line; const char* says; } lines[] = {
        {"", "no instruction"}, {"addd r3, r4, r5", "no instruction is called addd"}, {"add r3, r4", "rB is missing"}, {"add r3, r4, r5, r6", "too many operands"},
        {"add r3, r4, r32", "rB cannot hold r32"}, {"add r3, r4, f5", "rB cannot be 'f5'"}, {"addi r3, r4, 32768", "simm cannot hold 32768"}, {"addi r3, r4, -32769", "simm cannot hold"},
        {"ori r3, r4, -1", "uimm cannot hold"}, {"lwz r3, 8", "rA is missing"}, {"lwz r3, 8(r4", "a ) is missing"}, {"lwz r3, 8(4)", "rA cannot be '4'"}, {"ld r3, 6(r4)", "ds cannot hold 6"},
        {"b 0x103", "LI cannot hold"}, {"b 0x4000000", "LI cannot hold"}, {"bc 12, 2, 0x8000", "BD cannot hold"}, {"add.o r3, r4, r5", "no instruction is called add.o"},
        {"mr r3, r4", "no instruction is called mr"}, {"li r3, 0xzz", "no instruction is called li"}, {"addi r3, r4, 0xzz", "simm cannot be '0xzz'"}, {"rlwinm r3, r4, 32, 0, 31", "SH cannot hold 32"},
        {"psq_l f1, 2048(r4), 0, 0", "cannot hold 2048"}, {".long 0x123456789", "32 bits"}, {".long 1 2", "follows"}, {"cmpi 0, 0, r3, 1", "crfD cannot be '0'"}, {"add r3 r4 r5", "rA is missing"},
        {"addi r3, 0, 1", "rA cannot be '0'"}};
    for (const auto& l : lines) {
        uint32_t word = 0x5A5A5A5A;
        std::string error;
        CHECK(!assemble(l.line, 0, word, &error));
        CHECK_EQ(word, 0x5A5A5A5Au);
        CHECK(!assemble(l.line, 0, word));
        CHECK(error.find(l.says) != std::string::npos);
        if (error.find(l.says) == std::string::npos) std::printf("  '%s' says '%s'\n", l.line, error.c_str());
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(random_words);
RUN(known_words);
RUN(refused);
TEST_MAIN_END
