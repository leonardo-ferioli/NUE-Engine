// The instruction table: every instruction encodes and decodes to itself for the processors that have it, and is no instruction for the others.
#include "guest_asm.hpp"
#include "nue_test.h"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;

namespace {
uint32_t next_random() { static uint32_t s = 0x2545F491; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
constexpr Cpu kCpus[] = {Cpu::Cell, Cpu::Gekko, Cpu::Broadway, Cpu::Espresso};

// Two entries of the table may name the same word (a form and its special case): what comes back must match the pattern at least as closely.
TEST_CASE(round_trip) {
    for (size_t n = 1; n < size_t(Op::count); ++n) {
        const OpInfo& o = info(Op(n));
        if (o.ext == Ext::Vmx128) continue;
        for (int round = 0; round < 50; ++round) {
            uint32_t word = o.pattern;
            for (const Field f : o.operands) {
                if (f == Field::none) break;
                for (const auto& p : info(f).part) if (p.last != p.first) word |= (next_random() & ((1u << (p.last - p.first)) - 1)) << (32 - p.last);
            }
            for (const Cpu c : kCpus) {
                const Insn i = decode(word, 0x1000, profile(c));
                if (profile(c).has(o.ext)) {
                    CHECK(i.op != Op::invalid);
                    CHECK((word & info(i.op).mask) == info(i.op).pattern);
                } else CHECK(i.op != Op(n));
            }
        }
    }
}
TEST_CASE(known_words) {
    const Profile &cell = profile(Cpu::Cell), &gekko = profile(Cpu::Gekko);
    CHECK_STR(text(decode(0x7C0802A6, 0, gekko)).c_str(), "mfspr r0, 8");
    CHECK_STR(text(decode(0x9421FFE0, 0, gekko)).c_str(), "stwu r1, -32(r1)");
    CHECK_STR(text(decode(0x4BFFFFF1, 0x80003110, gekko)).c_str(), "bl 0x80003100");
    CHECK_STR(text(decode(0x7C6428AE, 0, gekko)).c_str(), "lbzx r3, r4, r5");
    CHECK_STR(text(decode(0x54A5F87E, 0, gekko)).c_str(), "rlwinm r5, r5, 31, 1, 31");
    CHECK_STR(text(decode(0x7C841A15, 0, gekko)).c_str(), "add. r4, r4, r3");
    CHECK_STR(text(decode(0x7C84FE76, 0, cell)).c_str(), "sradi r4, r4, 63");
    CHECK(decode(0xE8610028, 0, cell).op == Op::ld);
    CHECK(decode(0xE8610028, 0, gekko).op != Op::ld);
    CHECK(decode(0x1023282A, 0, gekko).op == Op::ps_add);             // on the Cell this word belongs to the vector unit, or to nothing
    CHECK(decode(0x1023282A, 0, cell).op != Op::ps_add);
    CHECK(decode(0x1000080A, 0, cell).op == Op::vaddfp);
    CHECK(decode(0x1000080A, 0, gekko).op != Op::vaddfp);
    CHECK(decode(0x00000000, 0, cell).op == Op::invalid);
}
TEST_CASE(operands) {
    const Insn i = decode(encode(Op::psq_l, {1, -8, 4, 1, 5}), 0, profile(Cpu::Broadway));
    CHECK(i.op == Op::psq_l);
    CHECK_EQ(i.rd(), 1u);
    CHECK_EQ(i.ps_offset(), -8);
    CHECK_EQ(i.ra(), 4u);
    CHECK_EQ(i.operand(Field::ps_W), 1);
    CHECK_EQ(i.operand(Field::ps_I), 5);
    const Insn s = decode(encode(Op::mtspr, {912, 3}), 0, profile(Cpu::Gekko));
    CHECK_EQ(s.spr(), 912u);
    const Insn r = decode(encode(Op::rldicl, {3, 4, 33, 40}, kRc), 0, profile(Cpu::Cell));
    CHECK_EQ(r.operand(Field::SH64), 33);
    CHECK_EQ(r.operand(Field::MB64), 40);
    CHECK(r.record());
    CHECK_EQ(decode(0x42400008 | 2, 0x100, profile(Cpu::Cell)).target(), 8u);         // absolute
    CHECK(find_profile("espresso") == &profile(Cpu::Espresso) && !find_profile("xenon"));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(round_trip);
RUN(known_words);
RUN(operands);
TEST_MAIN_END
