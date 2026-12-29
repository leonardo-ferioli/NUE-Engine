// The decoder of nue_mips_recomp: words of every processor, what they read and write, and words that a processor does not have.
#include "decode/instruction.hpp"
#include "nue_test.h"

using namespace nue::legacy::mips;
using recomp::decode;
using recomp::Instruction;

TEST_CASE(fields) {
    const Instruction i = decode(Profile::r3000a, 0x80010000, 0x27BDFFE8);                 // addiu sp, sp, -24
    CHECK(i.valid);
    CHECK(i.id == RABBITIZER_INSTR_ID_cpu_addiu);
    CHECK_EQ(i.rs(), 29u);
    CHECK_EQ(i.simm(), -24);
    CHECK_EQ(i.reads(), 1u << 29);
    CHECK_EQ(i.writes(), 1u << 29);
    CHECK(i.text().find("addiu") != std::string::npos);
    CHECK(decode(Profile::r3000a, 0, 0).nop());
}

TEST_CASE(control) {
    const Instruction jal = decode(Profile::vr4300, 0x80012348, 0x0C005000);
    CHECK(jal.jump() && jal.links() && !jal.returns() && jal.always());
    CHECK_EQ(jal.target(), 0x80014000u);
    CHECK_EQ(jal.writes(), 1u << 31);
    const Instruction ret = decode(Profile::vr4300, 0, 0x03E00008);
    CHECK(ret.returns() && ret.jump_register());
    const Instruction jalr = decode(Profile::allegrex, 0, 0x0320F809);
    CHECK(jalr.links() && !jalr.returns());
    CHECK_EQ(jalr.reads(), 1u << 25);
    CHECK_EQ(jalr.writes(), 1u << 31);
    const Instruction beql = decode(Profile::r5900, 0x00100000, 0x50850003);
    CHECK(beql.branch() && beql.likely() && !beql.always());
    CHECK_EQ(beql.target(), 0x00100010u);
    CHECK_EQ(beql.reads(), 1u << 4 | 1u << 5);
    CHECK(decode(Profile::r3000a, 0x1000, 0x1000FFFF).always());                            // b to itself
    CHECK_EQ(decode(Profile::r3000a, 0x1000, 0x1000FFFF).target(), 0x1000u);
    const Instruction bal = decode(Profile::r3000a, 0, 0x04110001);
    CHECK(bal.branch() && bal.links());
    CHECK_EQ(bal.writes(), 1u << 31);
}

TEST_CASE(load_delay) {
    const Instruction lw = decode(Profile::r3000a, 0, 0x8C820000);                          // lw v0, 0(a0)
    CHECK(lw.loads_late());
    CHECK_EQ(lw.writes(), 1u << 2);
    CHECK(!decode(Profile::allegrex, 0, 0x8C820000).loads_late());
    CHECK(decode(Profile::r3000a, 0, 0x98820003).reads() == (1u << 2 | 1u << 4));           // lwr keeps part of v0
    CHECK(decode(Profile::r3000a, 0, 0x48020000).loads_late());                             // mfc2 v0, r0
}

TEST_CASE(only_its_own_instructions) {
    CHECK(!decode(Profile::r3000a, 0, 0x50850003).valid);                                   // beql: MIPS II
    CHECK(!decode(Profile::r3000a, 0, 0x0085102D).valid);                                   // daddu: MIPS III
    CHECK(!decode(Profile::r3000a, 0, 0xFFFFFFFF).valid);
    CHECK(decode(Profile::r3000a, 0, 0x42000010).valid);                                    // rfe
    CHECK(decode(Profile::r3000a, 0, 0x4A180001).valid);                                    // rtps
    CHECK(!decode(Profile::iop, 0, 0x4A180001).valid);                                      // no geometry engine there
    CHECK(decode(Profile::vr4300, 0, 0x0085102D).id == RABBITIZER_INSTR_ID_cpu_daddu);
    CHECK(decode(Profile::r5900, 0, 0x70851008).id == RABBITIZER_INSTR_ID_r5900_paddw);
    CHECK(decode(Profile::allegrex, 0, 0x7C851000).id == RABBITIZER_INSTR_ID_r4000allegrex_ext);
}

TEST_CASE(r5900_results_in_rd) {
    const uint32_t sources = 1u << 4 | 1u << 5;
    for (const uint32_t word : {0x00851019u, 0x00851018u, 0x70851019u}) {                   // multu, mult, multu1 v0, a0, a1
        const Instruction i = decode(Profile::r5900, 0, word);
        CHECK(i.valid);
        CHECK_EQ(i.reads(), sources);
        CHECK_EQ(i.writes(), 1u << 2);
    }
    const Instruction two = decode(Profile::r5900, 0, 0x00850019);                          // multu a0, a1: only LO and HI
    CHECK(two.valid && two.id == RABBITIZER_INSTR_ID_cpu_multu);
    CHECK_EQ(two.reads(), sources);
    CHECK_EQ(two.writes(), 0u);
    CHECK(!decode(Profile::r5900, 0, 0x00851059).valid);                                    // bits 6 to 10 are no part of it
    CHECK(!decode(Profile::vr4300, 0, 0x00851019).valid);                                   // three operands: the R5900 only
    CHECK(!decode(Profile::allegrex, 0, 0x00851019).valid);
    for (const uint32_t word : {0x70001012u, 0x70001010u}) {                                // mflo1, mfhi1 v0
        const Instruction i = decode(Profile::r5900, 0, word);
        CHECK(i.valid);
        CHECK_EQ(i.reads(), 0u);
        CHECK_EQ(i.writes(), 1u << 2);
    }
}

TEST_CASE(allegrex_stores_and_fields) {
    for (const uint32_t word : {0xEBA00010u, 0xFBA00010u, 0xCBA00010u, 0xDBA00010u}) {      // sv.s, sv.q, lv.s, lv.q S000 or C000, 16(sp)
        const Instruction i = decode(Profile::allegrex, 0, word);
        CHECK(i.valid);
        CHECK_EQ(i.reads(), 1u << 29);
        CHECK_EQ(i.writes(), 0u);
    }
    const Instruction ins = decode(Profile::allegrex, 0, 0x7C827904);                       // ins v0, a0, 4, 12
    CHECK(ins.valid && ins.id == RABBITIZER_INSTR_ID_r4000allegrex_ins);
    CHECK_EQ(ins.reads(), 1u << 4 | 1u << 2);
    CHECK_EQ(ins.writes(), 1u << 2);
}

// They leave in rt whether they stored.
TEST_CASE(store_conditional) {
    for (const Profile profile : {Profile::vr4300, Profile::allegrex}) {
        const Instruction sc = decode(profile, 0, 0xE0820000);                              // sc v0, 0(a0)
        CHECK(sc.valid && sc.id == RABBITIZER_INSTR_ID_cpu_sc);
        CHECK_EQ(sc.reads(), 1u << 4 | 1u << 2);
        CHECK_EQ(sc.writes(), 1u << 2);
        CHECK_EQ(decode(profile, 0, 0xE0800000).writes(), 0u);                              // sc zero, 0(a0)
        CHECK_EQ(decode(profile, 0, 0xAC820000).writes(), 0u);                              // sw v0, 0(a0)
    }
    const Instruction scd = decode(Profile::vr4300, 0, 0xF0820000);                         // scd v0, 0(a0)
    CHECK(scd.valid && scd.id == RABBITIZER_INSTR_ID_cpu_scd);
    CHECK_EQ(scd.writes(), 1u << 2);
}

TEST_MAIN_BEGIN
RUN(fields);
RUN(control);
RUN(load_delay);
RUN(only_its_own_instructions);
RUN(r5900_results_in_rd);
RUN(allegrex_stores_and_fields);
RUN(store_conditional);
TEST_MAIN_END
