// The instructions on FPSCR: against the model from many states, and against the values that Andrew Church's tests of the two processors expect (cell-ppu.s, ppc750cl.s,
// section 4.6.8). After each one the host has to be in the mode that FPSCR says.
#include "float/harness.hpp"

#include <algorithm>

namespace nue::legacy::ppc::test {
namespace {
void check_host(uint32_t fpscr) {
    using F = PPCFPSCRRegister;
    const uint32_t csr = F::getcsr();
    CHECK_EQ(F::kHostToGuest[(csr & F::kRoundMask) >> F::kRoundShift], fpscr & 3);
    CHECK_EQ((csr & kPpcFlushResults) != 0, !kCell && (fpscr & 4) != 0);
    CHECK_EQ(csr & F::kFlushMask & ~kPpcFlushResults, 0u);
}

struct Change { uint32_t word; uint64_t f4; uint32_t before, after, field, cr; };       // `field` of CR has `cr` afterwards; 8: none does
}  // namespace

void status_against_the_model() {
    Guest& g = guest();
    Floats before;
    for (auto& f : before.f) { f[0] = noise(); if (!kCell) f[1] = noise(); }
    for (size_t n = g.list.status; n < g.list.words.size(); ++n) {
        const tool::Insn i = g.insn(n);
        CHECK(i.op != tool::Op::invalid);
        for (int k = 0; k < 60; ++k) {
            const uint32_t state = k == 0 ? 0 : k == 1 ? 0xFFFFFFFFu : k < 12 ? 0x80000000u >> (k * 7 % 32) : uint32_t(noise() >> 20);
            before.fpscr = summed_up(state, kCell);
            before.f[4][0] = k & 1 ? noise() : k & 2 ? ~uint64_t(0) : 0;
            before.cr = uint32_t(noise());
            Floats expected = before;
            FloatModel model(expected, kCell, kExact);
            CHECK(model.run(i));
            put(g.ctx, before);
            g.call(i.address);
            ++nue_test::checks();
            const uint32_t to = i.op == tool::Op::mffs ? i.rd() : 32;
            if (const Floats found = get(g.ctx); !same(expected, found, to, model.match)) report(i, before, expected, found);
            check_host(expected.fpscr);
        }
    }

    using tool::Op;
    using tool::encode;
    const uint32_t rc = tool::kRc;
    const Change known[] = {
        {encode(Op::mtfsf, {255, 4}), 0x12345678, 0, 0x72345678, 8, 0},                             // FEX and VX follow from the others
        {encode(Op::mtfsf, {255, 4}, rc), 0x12345678, 0, 0x72345678, 1, 7},
        {encode(Op::mtfsf, {255, 4}), 0x60000000, 0xFFFFF7FB, 0, 8, 0},                             // and are not written
        {encode(Op::mtfsf, {255, 4}), 0xFFFFF7FB, 0, 0xFFFFF7FB, 8, 0},
        {encode(Op::mtfsf, {8, 4}), 0, 0xFFFFF7FB, 0xFFFF07FB, 8, 0},
        {encode(Op::mtfsf, {128, 4}), 0x90000000, 0xFFFF07FB, 0xFFFF07FB, 8, 0},
        {encode(Op::mcrfs, {7, 0}), 0, 0x723C5678, 0x623C5678, 7, 7},                               // OX goes, and FEX stays because of XX
        {encode(Op::mcrfs, {4, 3}), 0, 0x623C5678, 0x62345678, 4, 12},                              // VXVC is an exception, FR beside it is not
        {encode(Op::mcrfs, {6, 1}), 0, 0x62345678, 0x20345678, 6, 2},
        {encode(Op::mcrfs, {5, 2}), 0, 0x20345678, 0x20045678, 5, 3},
        {encode(Op::mcrfs, {2, 5}), 0, 0x20045678, 0x00045078, 2, 6},                               // the last of the invalid operations, and VX with it
        {encode(Op::mtfsfi, {0, 1}), 0, 0, 0x10000000, 8, 0},                                       // here FX is not set by OX
        {encode(Op::mtfsfi, {2, 8}), 0, 0x10000000, 0x30800000, 8, 0},
        {encode(Op::mtfsb0, {28}), 0, 0x72345678, 0x72345670, 8, 0},
        {encode(Op::mtfsb0, {1}), 0, 0x72345670, 0x72345670, 8, 0},
        {encode(Op::mtfsb0, {3}, rc), 0, 0x72345670, 0x22345670, 1, 2},
        {encode(Op::mtfsb1, {16}), 0, 0x22345670, 0x2234D670, 8, 0},
        {encode(Op::mtfsb1, {1}), 0, 0x2234D670, 0x2234D670, 8, 0},
        {encode(Op::mtfsb1, {3}, rc), 0, 0x2234D670, 0xF234D670, 1, 15},                            // and here it is
    };
    for (const Change& k : known) {
        const auto at = std::find(g.list.words.begin(), g.list.words.end(), k.word);
        CHECK(at != g.list.words.end());
        if (at == g.list.words.end()) continue;
        before.fpscr = k.before;
        before.f[4][0] = k.f4;
        before.cr = 0;
        put(g.ctx, before);
        g.call(float_function(size_t(at - g.list.words.begin())));
        const Floats found = get(g.ctx);
        CHECK_EQ(found.fpscr, k.after);
        CHECK_EQ(found.cr, k.field < 8 ? k.cr << (28 - 4 * k.field) : 0u);
    }
    rest_mode();
    check_host(0);
}

}  // namespace nue::legacy::ppc::test
