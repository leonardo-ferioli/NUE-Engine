// Every instruction of list.hpp that computes, against the model: all pairs of the edges (all triples of fewer) in the four rounding modes, on the 750 family with and
// without FPSCR[NI], then numbers at random, and operands that show whether a single-precision result was rounded once.
#include "float/operands.hpp"

#include <algorithm>

namespace nue::legacy::ppc::test {
namespace {
uint64_t g_runs;

// An ARM64 host reads a denormal double as 0 while NI is on, which README.md says: such operands are left out there.
uint64_t for_host(uint64_t d, uint32_t fpscr) { return kFlushesOperands && fpscr & kPpcNi && is_denormal(d) ? d & kSign : d; }

void run(const tool::Insn& i, const Floats& before) {
    Guest& g = guest();
    Floats expected = before;
    FloatModel model(expected, kCell, kExact);
    ++nue_test::checks();
    ++g_runs;
    if (!model.run(i)) { ++nue_test::failures(); std::printf("  the model does not know %s\n", text(i).c_str()); return; }
    put(g.ctx, before);
    g.call(i.address);
    const bool compares = i.op == tool::Op::fcmpu || i.op == tool::Op::fcmpo;
    if (const Floats found = get(g.ctx); !same(expected, found, compares ? 32 : i.rd(), model.match)) report(i, before, expected, found);
}

// Puts operands into the registers that the instruction names, and says how many it has.
int fill(Floats& to, const tool::Insn& i, const Operands& o) {
    int n = 0;
    for (const tool::Field f : tool::info(i.op).operands) {
        if (f == tool::Field::frA) to.f[i.ra()][0] = for_host(o.a, to.fpscr);
        else if (f == tool::Field::frB) to.f[i.rb()][0] = for_host(o.b, to.fpscr);
        else if (f == tool::Field::frC) to.f[i.rc()][0] = for_host(o.c, to.fpscr);
        else continue;
        ++n;
    }
    return n;
}

template <class F> void each(const tool::Insn& i, bool all, F with) {
    const auto& e = edges();
    const auto& few = few_edges();
    if (all) {
        Floats counted;
        switch (fill(counted, i, {})) {
            case 1: for (const uint64_t b : e) with(Operands{0, b, 0}); break;
            case 2: for (const uint64_t a : e) for (const uint64_t b : e) with(Operands{a, b, b}); break;   // the second factor is C, the second summand B
            default: for (const uint64_t a : few) for (const uint64_t b : few) for (const uint64_t c : few) with(Operands{a, b, c});
        }
    }
    for (int k = 0; k < (all ? 2000 : 200); ++k) with(Operands{some_double(), some_double(), some_double()});
}
}  // namespace

void arithmetic_against_the_model() {
    const Guest& g = guest();
    Floats before;
    for (auto& f : before.f) { f[0] = noise(); if (!kCell) f[1] = noise(); }
    for (uint32_t state = 0; state < (kCell ? 4u : 8u); ++state) {
        before.fpscr = 0x90000000u | state;                             // the rounding mode, NI, and something for the record forms to put into CR1
        std::vector<tool::Op> seen;
        for (size_t n = 0; n < g.list.status; ++n) {
            const tool::Insn i = g.insn(n);
            CHECK(i.op != tool::Op::invalid && g.table.find(i.address) != g.table.miss());
            const bool all = std::find(seen.begin(), seen.end(), i.op) == seen.end();
            if (all) seen.push_back(i.op);
            each(i, all, [&](const Operands& o) {
                before.cr = uint32_t(noise());
                fill(before, i, o);
                run(i, before);
            });
        }
    }

    using tool::Op;
    uint64_t halfway = 0, wrong_twice = 0;
    for (size_t n = 0; n < g.list.status; ++n) {
        const tool::Insn i = g.insn(n);
        const bool sum = i.op == Op::fmadds || i.op == Op::fmsubs || i.op == Op::fnmadds || i.op == Op::fnmsubs;
        const bool other = i.op == Op::fadds || i.op == Op::fsubs || i.op == Op::fmuls || i.op == Op::fdivs || i.op == Op::fsqrts;
        if (i.record() || i.rd() != 3 || i.ra() == 3 || i.rb() == 3 || (!sum && !(other && kExact))) continue;
        for (int k = 0; k < 6000; ++k) {
            rest_mode();
            const Operands o = near_halfway(i.op);
            before.fpscr = 0x90000000u | (k % 3 ? 0 : k / 3 % (kCell ? 4 : 8));
            fill(before, i, o);
            run(i, before);
            if (!sum) continue;
            Soft twice, once;                                           // how often two roundings would have shown
            once.single = true;
            const bool subtract = i.op == Op::fmsubs || i.op == Op::fnmsubs;
            const uint64_t first = twice.multiply_add(o.a, o.c, o.b, subtract);
            const Parts p = parts(first);
            halfway += p.exponent + 52 >= -126 && (p.m & 0x1FFFFFFF) == 0x10000000;
            wrong_twice += once.round(first) != once.multiply_add(o.a, o.c, o.b, subtract);
        }
    }
    rest_mode();
    std::printf("  %llu runs; of the sums %llu came out halfway between two singles, and %llu would be wrong if rounded twice\n", (unsigned long long)g_runs, (unsigned long long)halfway,
                (unsigned long long)wrong_twice);
    CHECK(g_runs > 500000);
    CHECK(wrong_twice > 2000);
}

}  // namespace nue::legacy::ppc::test
