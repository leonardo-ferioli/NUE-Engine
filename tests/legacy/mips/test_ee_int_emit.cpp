// The translators of the Emotion Engine's whole-number instructions by themselves (emit/r5900.cpp, emit/mmi*.cpp): that no word of the group is left without a translation, and the text for the cases where it is not the
// plain call: $0, copies, devices, the second pair of HI and LO. What the text does when it runs is test_ee_int's business.
#include "emit/groups.hpp"

#include "ee_int_operations.hpp"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;
using namespace nue::legacy::mips::test;

namespace {
// Everything that a Unit looks at, for a program with one function
struct Bench {
    Program program;
    Config config;
    Analysis analysis;
    Problems problems;
    explicit Bench(Profile profile = Profile::r5900) {
        program.profile = profile;
        program.sections.resize(1);
        program.sections[0].name = ".text";
        program.sections[0].address = 0x00100000;
        program.sections[0].code = true;
        analysis.functions.resize(1);
        analysis.functions[0].address = 0x00100000;
        analysis.functions[0].size = 4;
    }
    // The text of one word, or "none" when neither of the two groups knows it
    std::string text(uint32_t word) {
        std::string out;
        Unit unit(program, config, analysis, 0, out, problems);
        const Instruction i = decode(program.profile, 0x00100000, word);
        const bool known = i.valid && (emit_r5900(unit, i) || emit_mmi(unit, i));
        CHECK(problems.list().empty());
        return known ? out : "none";
    }
};
uint32_t first_word(void (*append)(Assembler&)) {
    Assembler a(0x00100000);
    append(a);
    const std::vector<uint8_t> bytes = a.finish();
    return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
}
void expect(Bench& bench, void (*append)(Assembler&), const char* wanted) {
    const std::string got = bench.text(first_word(append));
    CHECK_STR(got.c_str(), wanted);
}
}  // namespace

// Every function and every place in the sub-groups of opcode 0x1C, with registers and with $0 in each field. The decoder says which of them the processor has: a field that has to be 0 refuses the others.
TEST_CASE(no_word_is_left) {
    Bench bench;
    std::set<RabbitizerInstrId> known;
    unsigned untranslated = 0;
    for (uint32_t function = 0; function < 64; ++function) for (uint32_t sa = 0; sa < 32; ++sa) for (uint32_t registers = 0; registers < 8; ++registers) {
        const uint32_t word = 0x1Cu << 26 | (registers & 1 ? 4u << 21 : 0) | (registers & 2 ? 5u << 16 : 0) | (registers & 4 ? 2u << 11 : 0) | sa << 6 | function;
        const Instruction i = decode(Profile::r5900, 0x00100000, word);
        if (!i.valid) continue;
        known.insert(i.id);
        if (bench.text(word) == "none") { ++untranslated; std::printf("  %08X: %s\n", unsigned(word), i.text().c_str()); }
    }
    CHECK_EQ(untranslated, 0u);
    // By the processor's table: 13 for one register and 6 shifts beside the sub-groups, 25 in MMI0, 18 in MMI1, 22 in MMI2, 13 in MMI3, five pmfhl and one pmthl
    CHECK_EQ(known.size(), size_t(13 + 6 + 25 + 18 + 22 + 13 + 5 + 1));
}

// The assembler of the tests and the decoder know the same instructions by the same names, whatever the registers are.
TEST_CASE(names) {
    for (const Operation& o : kOperations) {
        Assembler a(0x00100000);
        o.append(a, v0, a0, a1, 3);
        const std::vector<uint8_t> bytes = a.finish();
        const Instruction i = decode(Profile::r5900, 0, uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24);
        CHECK(i.valid);
        std::string name = i.text();
        name.resize(name.find(' ') == std::string::npos ? name.size() : name.find(' '));
        for (char& c : name) if (c == '.') c = '_';
        if (i.id == RABBITIZER_INSTR_ID_cpu_multu) CHECK_STR(o.name, "multu");                 // with rd: its table does not have that form, and writes the word as data
        else CHECK_STR(name.c_str(), o.name);
        // What the analysis is told about registers
        const uint32_t x = 1u << a0, y = 1u << a1, d = 1u << v0;
        const uint32_t reads = o.form == Form::two || o.form == Form::divide ? x | y : o.form == Form::from ? 0 : x, writes = o.form == Form::divide || o.form == Form::to ? 0 : d;
        if (i.reads() != reads || i.writes() != writes) std::printf("  %s\n", o.name);
        CHECK_EQ(i.reads(), reads);
        CHECK_EQ(i.writes(), writes);
    }
}

TEST_CASE(whole_registers) {
    Bench b;
    expect(b, [](Assembler& a) { ee::paddw(a, v0, a0, a1); }, "    ctx.r[2] = ops::mmi::paddw(ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::paddw(a, a0, zero, a0); }, "    ctx.r[4] = ops::mmi::paddw(Reg128{}, ctx.r[4]);\n");
    expect(b, [](Assembler& a) { ee::paddw(a, zero, a0, a1); }, "");
    expect(b, [](Assembler& a) { ee::pabsw(a, v0, a1); }, "    ctx.r[2] = ops::mmi::pabsw(ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::psllvw(a, v0, a0, a1); }, "    ctx.r[2] = ops::mmi::psllvw(ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::psraw(a, v0, a1, 31); }, "    ctx.r[2] = ops::mmi::psraw(ctx.r[5], 31);\n");
    expect(b, [](Assembler& a) { ee::qfsrv(a, v0, a0, a1); }, "    ctx.r[2] = ops::mmi::qfsrv(ctx.r[4], ctx.r[5], ctx.sa);\n");
    // copies
    expect(b, [](Assembler& a) { ee::por(a, v0, a0, zero); }, "    ctx.r[2] = ctx.r[4];\n");
    expect(b, [](Assembler& a) { ee::por(a, v0, zero, a1); }, "    ctx.r[2] = ctx.r[5];\n");
    expect(b, [](Assembler& a) { ee::por(a, v0, zero, zero); }, "    ctx.r[2] = Reg128{};\n");
    expect(b, [](Assembler& a) { ee::por(a, v0, a0, a1); }, "    ctx.r[2] = ops::mmi::por(ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::paddub(a, v0, a0, zero); }, "    ctx.r[2] = ctx.r[4];\n");
}

TEST_CASE(hi_and_lo) {
    Bench b;
    expect(b, [](Assembler& a) { ee::pmaddh(a, v0, a0, a1); }, "    ctx.r[2] = ops::mmi::pmaddh(ctx.hi, ctx.lo, ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::pmaddh(a, zero, a0, a1); }, "    ops::mmi::pmaddh(ctx.hi, ctx.lo, ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::pdivbw(a, a0, a1); }, "    ops::mmi::pdivbw(ctx.hi, ctx.lo, ctx.r[4], ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::pmfhi(a, v0); }, "    ctx.r[2] = ctx.hi;\n");
    expect(b, [](Assembler& a) { ee::pmfhi(a, zero); }, "");
    expect(b, [](Assembler& a) { ee::pmtlo(a, a0); }, "    ctx.lo = ctx.r[4];\n");
    expect(b, [](Assembler& a) { ee::pmthi(a, zero); }, "    ctx.hi = Reg128{};\n");
    expect(b, [](Assembler& a) { ee::pmfhl_sh(a, v0); }, "    ctx.r[2] = ops::mmi::pmfhl_sh(ctx.hi, ctx.lo);\n");
    expect(b, [](Assembler& a) { ee::pmthl_lw(a, a0); }, "    ops::mmi::pmthl_lw(ctx.hi, ctx.lo, ctx.r[4]);\n");
}

TEST_CASE(one_register) {
    Bench b;
    expect(b, [](Assembler& a) { ee::mult(a, v0, a0, a1); }, "    set32(ctx.r[2], ops::r5900::mult<0>(ctx.hi, ctx.lo, lo32(ctx.r[4]), lo32(ctx.r[5])));\n");
    expect(b, [](Assembler& a) { ee::mult(a, zero, a0, a1); }, "    ops::r5900::mult<0>(ctx.hi, ctx.lo, lo32(ctx.r[4]), lo32(ctx.r[5]));\n");
    expect(b, [](Assembler& a) { ee::multu(a, v0, a0, zero); }, "    set32(ctx.r[2], ops::r5900::multu<0>(ctx.hi, ctx.lo, lo32(ctx.r[4]), 0u));\n");
    expect(b, [](Assembler& a) { ee::madd1(a, v0, a0, a1); }, "    set32(ctx.r[2], ops::r5900::madd<1>(ctx.hi, ctx.lo, lo32(ctx.r[4]), lo32(ctx.r[5])));\n");
    expect(b, [](Assembler& a) { ee::divu1(a, a0, a1); }, "    ops::r5900::divu<1>(ctx.hi, ctx.lo, lo32(ctx.r[4]), lo32(ctx.r[5]));\n");
    expect(b, [](Assembler& a) { ee::mflo1(a, v0); }, "    set64(ctx.r[2], ctx.lo.u64[1]);\n");
    expect(b, [](Assembler& a) { ee::mflo1(a, zero); }, "");
    expect(b, [](Assembler& a) { ee::mthi1(a, a0); }, "    ctx.hi.u64[1] = lo64(ctx.r[4]);\n");
    expect(b, [](Assembler& a) { ee::plzcw(a, v0, a0); }, "    set64(ctx.r[2], ops::r5900::plzcw(lo64(ctx.r[4])));\n");
    expect(b, [](Assembler& a) { ee::mfsa(a, v0); }, "    set64(ctx.r[2], ctx.sa);\n");
    expect(b, [](Assembler& a) { ee::mtsa(a, a0); }, "    ctx.sa = ops::r5900::mtsa(lo32(ctx.r[4]));\n");
    expect(b, [](Assembler& a) { ee::mtsab(a, zero, 4); }, "    ctx.sa = ops::r5900::mtsab(0u, 0x4u);\n");
    expect(b, [](Assembler& a) { ee::mtsah(a, a0, -1); }, "    ctx.sa = ops::r5900::mtsah(lo32(ctx.r[4]), 0xFFFFu);\n");
}

TEST_CASE(quadwords) {
    Bench b;
    expect(b, [](Assembler& a) { ee::lq(a, v0, 16, a0); }, "    ctx.r[2] = MIPS_LOAD_U128(lo32(ctx.r[4]) + 0x10u);\n");
    expect(b, [](Assembler& a) { ee::lq(a, v0, 16, sp); }, "    ctx.r[2] = MIPS_RAM_LOAD_U128(lo32(ctx.r[29]) + 0x10u);\n");
    expect(b, [](Assembler& a) { ee::lq(a, zero, 0, a0); }, "    (void)(MIPS_LOAD_U128(lo32(ctx.r[4])));\n");
    expect(b, [](Assembler& a) { ee::sq(a, a1, 0, a0); }, "    MIPS_STORE_U128(lo32(ctx.r[4]), ctx.r[5]);\n");
    expect(b, [](Assembler& a) { ee::sq(a, zero, 0, sp); }, "    MIPS_RAM_STORE_U128(lo32(ctx.r[29]), Reg128{});\n");
    b.config.device_accesses.insert(0x00100000);                 // a FIFO of the console, by its address in the configuration
    expect(b, [](Assembler& a) { ee::lq(a, v0, 0, a0); }, "    ctx.r[2] = ctx.host->device_read128(ctx, (lo32(ctx.r[4])) & ~15u);\n");
    expect(b, [](Assembler& a) { ee::sq(a, a1, 0, a0); }, "    ctx.host->device_write128(ctx, (lo32(ctx.r[4])) & ~15u, ctx.r[5]);\n");
}

// The number 0x1C and the others mean something else elsewhere: these groups answer for the Emotion Engine only.
TEST_CASE(other_processors) {
    for (const Profile profile : {Profile::r3000a, Profile::iop, Profile::vr4300, Profile::allegrex}) {
        Bench b(profile);
        CHECK(b.text(0x00850019) == "none");                     // multu a0, a1, which they all have: emit/muldiv.cpp
        CHECK(b.text(0x70851008) == "none");                     // paddw v0, a0, a1
    }
}

TEST_MAIN_BEGIN
RUN(no_word_is_left);
RUN(names);
RUN(whole_registers);
RUN(hi_and_lo);
RUN(one_register);
RUN(quadwords);
RUN(other_processors);
TEST_MAIN_END
