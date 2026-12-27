// Every input of every operation on registers and flags, against hashes from a model that is not this code (golden.hpp).
//   two operands      for C in 0, 1: for A: for v:  F at entry is C alone; hashed: A, F
//   one operand       for F in 00, 10, ... F0: for A;  hashed: A, F
//   ADD HL,BC         for i in 0..65535: HL = i * 40503, BC = i * 30011 + 12345, F = (i & 1) << 7;  hashed: H, L, F
//   SP + e8           for SP in 0000-00FF, FF00-FFFF: for e:  F = F0;  hashed: high, low, F
#include "nue_legacy/sm83/ops.hpp"
#include "golden.hpp"
#include "nue_test.h"

using namespace nue::legacy::sm83;

namespace {
struct Hash {
    uint64_t h = 0xCBF29CE484222325ull;
    void add(uint8_t v) { h = (h ^ v) * 0x100000001B3ull; }
};
uint64_t golden(const char* name) {
    for (const test::GoldenOperation& o : test::kOperations) if (!std::strcmp(o.name, name)) return o.hash;
    std::printf("  no golden value for %s\n", name);
    return 0;
}
void two(const char* name, void (*op)(Context&, uint8_t)) {
    Hash hash;
    for (unsigned carry = 0; carry < 2; ++carry) for (unsigned a = 0; a < 256; ++a) for (unsigned v = 0; v < 256; ++v) {
        Context c;
        c.a = uint8_t(a);
        c.f = uint8_t(carry << 4);
        op(c, uint8_t(v));
        hash.add(c.a);
        hash.add(c.f);
    }
    if (hash.h != golden(name)) std::printf("  %s\n", name);
    CHECK(hash.h == golden(name));
}
template <class Op> void one(const char* name, Op op) {
    Hash hash;
    for (unsigned f = 0; f < 16; ++f) for (unsigned a = 0; a < 256; ++a) {
        Context c;
        c.a = uint8_t(a);
        c.f = uint8_t(f << 4);
        op(c);
        hash.add(c.a);
        hash.add(c.f);
    }
    if (hash.h != golden(name)) std::printf("  %s\n", name);
    CHECK(hash.h == golden(name));
}
}  // namespace

TEST_CASE(two_operands) {
    two("ADD", ops::add);
    two("ADC", ops::adc);
    two("SUB", ops::sub);
    two("SBC", ops::sbc);
    two("AND", ops::and_);
    two("XOR", ops::xor_);
    two("OR", ops::or_);
    two("CP", ops::cp);
}

TEST_CASE(one_operand) {
    one("INC A", [](Context& c) { c.a = ops::inc(c, c.a); });
    one("DEC A", [](Context& c) { c.a = ops::dec(c, c.a); });
    one("RLCA", ops::rotate_a<ops::rlc>);
    one("RRCA", ops::rotate_a<ops::rrc>);
    one("RLA", ops::rotate_a<ops::rl>);
    one("RRA", ops::rotate_a<ops::rr>);
    one("DAA", ops::daa);
    one("CPL", ops::cpl);
    one("SCF", ops::scf);
    one("CCF", ops::ccf);
    one("RLC A", [](Context& c) { c.a = ops::rlc(c, c.a); });
    one("RRC A", [](Context& c) { c.a = ops::rrc(c, c.a); });
    one("RL A", [](Context& c) { c.a = ops::rl(c, c.a); });
    one("RR A", [](Context& c) { c.a = ops::rr(c, c.a); });
    one("SLA A", [](Context& c) { c.a = ops::sla(c, c.a); });
    one("SRA A", [](Context& c) { c.a = ops::sra(c, c.a); });
    one("SWAP A", [](Context& c) { c.a = ops::swap(c, c.a); });
    one("SRL A", [](Context& c) { c.a = ops::srl(c, c.a); });
    for (unsigned n = 0; n < 8; ++n) {
        const char name[] = {'B', 'I', 'T', ' ', char('0' + n), ',', 'A', 0};
        one(name, [n](Context& c) { ops::bit(c, n, c.a); });
    }
}

TEST_CASE(sixteen_bits) {
    Hash hl_hash, sp_hash;
    for (unsigned i = 0; i < 65536; ++i) {
        Context c;
        set_hl(c, i * 40503);
        c.f = uint8_t((i & 1) << 7);
        ops::add_hl(c, uint16_t(i * 30011 + 12345));
        hl_hash.add(c.h);
        hl_hash.add(c.l);
        hl_hash.add(c.f);
    }
    CHECK(hl_hash.h == golden("ADD HL,BC"));
    for (unsigned base = 0; base < 0x10000; base += 0xFF00) for (unsigned low = 0; low < 256; ++low) for (unsigned e = 0; e < 256; ++e) {
        Context c;
        c.sp = uint16_t(base | low);
        c.f = 0xF0;
        const uint16_t r = ops::add_sp(c, uint8_t(e));
        sp_hash.add(uint8_t(r >> 8));
        sp_hash.add(uint8_t(r));
        sp_hash.add(c.f);
    }
    CHECK(sp_hash.h == golden("ADD SP,e"));
    CHECK(sp_hash.h == golden("LD HL,SP+e"));
}

TEST_CASE(conditions) {
    Context c;
    for (unsigned f = 0; f < 4; ++f) {
        c.f = uint8_t((f & 1 ? kZ : 0) | (f & 2 ? kC : 0));
        CHECK(ops::when<0>(c) == !(f & 1) && ops::when<1>(c) == ((f & 1) != 0) && ops::when<2>(c) == !(f & 2) && ops::when<3>(c) == ((f & 2) != 0));
        for (unsigned i = 0; i < 4; ++i) CHECK(ops::when(c, i) == (((f >> (i >> 1) & 1) != 0) == ((i & 1) != 0)));
    }
}

TEST_MAIN_BEGIN
RUN(two_operands);
RUN(one_operand);
RUN(sixteen_bits);
RUN(conditions);
TEST_MAIN_END
