// Every vector instruction that computes, as recompiled code, against the model: the edges of each size of element, floats of every kind, numbers at random; with and
// without VSCR[NJ], in two rounding modes of FPSCR, which must not reach the vector unit.
#include "altivec/harness.hpp"

#include <algorithm>

namespace nue::legacy::ppc::test {
namespace {
constexpr uint32_t kDown = 3;                                           // FPSCR[RN]: towards minus infinity

void fill(Vectors& s, const tool::Insn& i) {
    for (const uint32_t n : {i.ra(), i.rb(), i.rc()}) s.v[n] = some_vector(i.op);
    if (noise() % 4 == 0)                                               // some words of A in B too, as they are or with the other sign
        for (int w = 0; w < 4; ++w)
            if (const uint64_t x = noise() >> 8; x & 1) set_element<uint32_t>(s.v[i.rb()], w, element<uint32_t>(s.v[i.ra()], w) ^ (x & 2 ? 0x80000000u : 0u));
    level_counts(s, i);
}
Vectors some_state(uint32_t k) {
    Vectors s;
    for (Bytes& b : s.v) for (uint8_t& x : b) x = uint8_t(noise() >> 16);
    s.cr = uint32_t(noise());
    s.vscr = (k & 1 ? kPpcNonJava : 0) | uint32_t(noise() >> 40 & 1);
    s.fpscr = k & 2 && kRules.modes ? kDown : 0;                        // with skip_flush_mode nothing keeps it from the vector unit
    return s;
}
bool run(const tool::Insn& i, const Vectors& before) {
    VectorGuest& g = guest();
    Vectors expected = before;
    Freedom freedom;
    ++nue_test::checks();
    if (!model(expected, i, freedom)) { ++nue_test::failures(); std::printf("  the model does not know %s\n", text(i).c_str()); return false; }
    put(g.ctx, before);
    g.call(i.address);
    const Vectors found = get(g.ctx);
    if (same(expected, found, i.rd(), freedom)) return true;
    report(i, before, expected, found);
    return false;
}
}  // namespace

void values_against_the_model() {
    VectorGuest& g = guest();
    uint64_t runs = 0, cut = 0;
    std::vector<tool::Op> ops;
    for (size_t n = 0; n < g.words.size(); ++n) {
        const tool::Insn i = g.insn(n);
        CHECK(i.op != tool::Op::invalid && g.table.find(i.address) != g.table.miss());
        if (std::find(ops.begin(), ops.end(), i.op) == ops.end()) ops.push_back(i.op);
        const bool first = i.rd() == 3 && i.ra() != 3 && i.ra() != i.rb();
        Vectors before;
        for (uint32_t k = 0; k < (first ? 1200u : 120u); ++k) {
            if (k % 40 == 0) before = some_state(k / 40);
            fill(before, i);
            if (!run(i, before)) break;                                 // one report for each instruction is enough
            ++runs;
            cut += (g.ctx.vscr & ~before.vscr) & kPpcSat;
        }
    }
    int expected = 0;                                                   // the instructions of the table, but for loads, stores, hints and VSCR
    for (size_t k = 1; k < size_t(tool::Op::count); ++k) expected += tool::info(tool::Op(k)).ext == tool::Ext::Altivec;
    CHECK_EQ(int(ops.size()), expected - 25);
    std::printf("  %d instructions in %d forms, %llu runs, SAT set in %llu\n", int(ops.size()), int(g.words.size()), (unsigned long long)runs, (unsigned long long)cut);
    CHECK(runs > 150000 && cut > 5000);
}

// The other direction: were the code of an instruction that of another one, would these operands show it? The code of each is held against the model of every other one
// with the same operands.
void every_instruction_is_told_apart() {
    VectorGuest& g = guest();
    std::vector<tool::Insn> list;
    for (size_t n = 0; n < g.words.size(); ++n)
        if (const tool::Insn i = g.insn(n); i.rd() == 3 && (!has_field(i.op, tool::Field::vA) || (i.ra() == 4 && i.rb() == 5)) && (!has_number(i.op) || i.operand(tool::info(i.op).operands[has_field(i.op, tool::Field::vsimm) ? 1 : has_field(i.op, tool::Field::SHB) ? 3 : 2]) == 5)) list.push_back(i);
    int pairs = 0;
    for (const tool::Insn& x : list) {
        std::vector<const tool::Insn*> open;
        for (const tool::Insn& y : list) if (y.word != x.word) open.push_back(&y);
        pairs += int(open.size());
        for (uint32_t k = 0; k < 400 && !open.empty(); ++k) {
            Vectors before = some_state(k);
            fill(before, k & 1 ? x : *open.front());
            level_counts(before, x);
            put(g.ctx, before);
            g.call(x.address);
            const Vectors found = get(g.ctx);
            std::erase_if(open, [&](const tool::Insn* y) {
                Vectors other = before;
                Freedom freedom;
                return !model(other, *y, freedom) || !same(other, found, 3, freedom);
            });
        }
        CHECK(open.empty());
        for (const tool::Insn* y : open) std::printf("  nothing told %s from %s\n", text(x).c_str(), text(*y).c_str());
    }
    std::printf("  %d instructions, %d pairs\n", int(list.size()), pairs);
    CHECK(list.size() > 140);
}

// a * c + b where a sum in double ends exactly between two singles though the true one does not: there two roundings give another single than one.
void sums_rounded_once() {
    if (!kRules.fused && !kRules.exact) return;
    VectorGuest& g = guest();
    int wrong_twice = 0;
    for (size_t n = 0; n < g.words.size(); ++n) {
        const tool::Insn i = g.insn(n);
        if ((i.op != tool::Op::vmaddfp && i.op != tool::Op::vnmsubfp) || i.rd() != 3 || i.ra() != 4 || i.rb() != 5) continue;
        for (int k = 0; k < 4000; ++k) {
            Vectors before = some_state(uint32_t(k));
            for (int w = 0; w < 4; ++w) {
                const uint64_t x = noise();
                const uint32_t e = 60 + uint32_t(x % 120), off = 1 + uint32_t(x >> 8 & 0xFF);
                const uint32_t b = (uint32_t(x >> 32) & 0x807FFFFFu) | 1u | e << 23;                         // odd: a tie goes away from it
                const uint32_t a = (uint32_t(x >> 20) & 0x80000000u) | (e - 12) << 23 | off;                 // (1 + off * 2^-23) times (1 - off * 2^-23), 24 places below b
                const uint32_t c = (uint32_t(127 - 12) << 23) - 2 * off;
                set_element<uint32_t>(before.v[4], w, a);
                set_element<uint32_t>(before.v[5], w, b);
                set_element<uint32_t>(before.v[i.rc()], w, c);
                Soft first, once;                                       // to double, then to single; and at once
                once.single = true;
                const uint64_t twice = once.round(first.multiply_add(widen(a), widen(c), widen(b), false));
                wrong_twice += twice != once.multiply_add(widen(a), widen(c), widen(b), false);
            }
            if (!run(i, before)) break;
        }
    }
    std::printf("  %d sums that two roundings get wrong\n", wrong_twice);
    CHECK(wrong_twice > 5000);
}

}  // namespace nue::legacy::ppc::test
