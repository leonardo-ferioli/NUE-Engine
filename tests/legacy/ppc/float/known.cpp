// Results that others saw on the consoles, so that the model is not the only judge: what Andrew Church's tests expect (ppc750cl.s ran on a Wii U, cell-ppu.s on a Cell;
// "No copyright is claimed on this file"), and estimates of an Xbox 360, whose processor has the Cell's unit, from the tests of rexglue-sdk (BSD-3-Clause, tests/unit/ppc/
// estimate_cases.h; licence in src/legacy/ppc/licenses).
#include "float/harness.hpp"

#include <algorithm>

namespace nue::legacy::ppc::test {
namespace {
using tool::Op;
constexpr uint64_t kOne = 0x3FF0000000000000, kOneAndHalf = 0x3FF8000000000000, kTwo = 0x4000000000000000, kHalf = 0x3FE0000000000000;
constexpr uint64_t kThird4 = 0x3FF5555555555555, kLargest = 0x7FEFFFFFFFFFFFFF, kLargestSingle = 0x47EFFFFFE0000000, k2to128 = 0x47F0000000000000;
constexpr uint64_t kBelowTwo = 0x3FFFFFFFE0000000;                      // the single under 2

enum When : uint8_t { Always, IfExact, IfExactOn750, IfExactOnCell };   // Always: also without exact_single
struct Known { Op op; uint64_t a, c, b; uint32_t mode; uint64_t result; When when; };
// a op b, a * c, a * c + b
const Known kKnown[] = {
    {Op::fadds, 0x3FFFFFFFFFFFFFFF, 0, 0x3CB0000000000000, 1, kTwo, IfExact},                                    // operands are not cut to singles
    {Op::fadds, k2to128, 0, kSign | kLargestSingle, 0, 0x4670000000000000, IfExactOn750},
    {Op::fadds, k2to128, 0, kSign | kLargestSingle, 0, kDefaultNaN, IfExactOnCell},                              // the Cell takes no such number,
    {Op::fadds, kSign | kLargestSingle, 0, k2to128, 0, kDefaultNaN, IfExactOnCell},
    {Op::fmuls, k2to128, 0, 0, 0, kDefaultNaN, IfExactOnCell},
    {Op::fmuls, 0, k2to128, 0, 0, kDefaultNaN, IfExactOnCell},
    {Op::fdivs, k2to128, 0, kTwo, 0, 0x47E0000000000000, IfExact},
    {Op::fdivs, k2to128, 0, kHalf, 0, 0x4800000000000000, IfExactOnCell},                                        // but divides it, and leaves the result a double
    {Op::fdivs, 0x4800000000000000, 0, kOneAndHalf, 0, 0x47F5555555555555, IfExactOnCell},
    {Op::fdivs, 0x3FFAAAAAB8000000, 0, 0x3FF4000000000000, 0, 0x3FF5555560000000, IfExact},
    {Op::fdivs, 0x3FFAAAAAB8000000, 0, 0x3FF5555560000000, 0, 0x3FF4000000000000, IfExact},
    {Op::fmuls, kThird4, kOneAndHalf, 0, 2, kTwo, IfExact},
    {Op::fmuls, kThird4 + 1, kOneAndHalf, 0, 1, kTwo, IfExact},
    {Op::fmuls, kOneAndHalf, kThird4 + 1, 0, 1, kBelowTwo, IfExactOn750},                                        // C has 25 bits on the 750 family, A all of them
    {Op::fmuls, kOneAndHalf, kThird4 + 1, 0, 1, kTwo, IfExactOnCell},
    {Op::fmuls, kOneAndHalf, 0x3FF5555554000000, 0, 2, kTwo, IfExactOn750},
    {Op::fmuls, kOneAndHalf, 0x3FF5555550000000, 0, 1, kBelowTwo, IfExactOn750},
    {Op::fmuls, kOneAndHalf, 0x3FF5555558000000, 0, 1, kTwo, IfExactOn750},                                      // half goes up in every mode
    {Op::fmuls, kLargest, kLargest, 0, 0, kInfinity, IfExactOn750},
    {Op::fmuls, 1, kLargest, 0, 0, 0x3CD0000000000000, IfExactOn750},                                            // C becomes 2^1024, and that is not infinite
    {Op::fmuls, kSign | 1, kLargest, 0, 0, 0xBCD0000000000000, IfExactOn750},
    {Op::fmuls, kOne, 0x3FEFFFFFF8000000, 0, 0, kOne, IfExactOn750},
    {Op::fmuls, 0x7FE0000000000000, 0x0000000003FFFFFF, 0, 1, 0x3E60000000000000, IfExactOn750},                 // a denormal C has its 25 bits too
    {Op::fmuls, 0x7FE0000000000000, 0x0000000001FFFFFF, 0, 1, 0x3E4FFFFFE0000000, IfExactOn750},
    {Op::fmuls, 0x7FE0000000000000, 0x8000000003FFFFFF, 0, 1, 0xBE60000000000000, IfExactOn750},
    {Op::fmadds, 0x47DFE02000000000, 0x3FF0100000000000, 0x36A0000000000000, 0, 0x47E0000020000000, Always},     // one rounding: B is next to nothing and decides
    {Op::fmadds, 0x36A0000000000000, kOneAndHalf, kSign | 1, 0, 0x36A0000000000000, Always},                     // and so among the denormal singles
    {Op::fmadds, kLargestSingle, kTwo, kSign | kLargestSingle, 0, kLargestSingle, Always},                       // the product is out of range, the sum is not
    {Op::fmadds, kTwo, kLargestSingle, kSign | kLargestSingle, 0, kLargestSingle, Always},
    {Op::fmadds, 0x3FF5555560000000, kOneAndHalf, 0, 2, 0x4000000020000000, Always},
    {Op::fmadds, 0x3FF5555560000000, kOneAndHalf, 0xBE70000000000000, 2, kTwo, Always},
    {Op::fmadds, 0x3810000000000000, 0x3810000000000000, 0xB810000000000000, 0, 0xB810000000000000, Always},
    {Op::fmadds, kOne, 0x4150000030000000, 0xBFF0000000000000, 0, 0x414FFFFFE0000000, Always},                   // the product is not rounded
    {Op::fmadds, kThird4, kOneAndHalf, 0x3CA0000000000000, 1, kTwo, Always},
    {Op::fmadds, kOneAndHalf, kThird4, 0x3CA0000000000000, 1, kBelowTwo, IfExactOn750},
    {Op::fmadds, kOneAndHalf, kThird4, 0x3CA0000000000000, 1, kTwo, IfExactOnCell},
    {Op::fmadds, k2to128, kHalf, 0, 0, 0x47E0000000000000, IfExactOn750},
    {Op::fmadds, k2to128, kHalf, 0, 0, kDefaultNaN, IfExactOnCell},
    {Op::fmadds, kOne, kSign | kLargestSingle, k2to128, 0, 0x4670000000000000, IfExactOn750},
    {Op::fmadds, kOne, kSign | kLargestSingle, k2to128, 0, kDefaultNaN, IfExactOnCell},
    {Op::fmadds, kLargest, kOne, kSign | kLargest, 0, 0, IfExactOn750},
    {Op::fmadds, kOne, kLargest, kSign | kLargest, 0, kInfinity, IfExactOn750},
    {Op::fmadds, kHalf, kLargest, kSign | kLargest, 0, kInfinity | kSign, IfExactOn750},
    {Op::fmadds, 0, kLargest, kOne, 0, kOne, IfExactOn750},
    {Op::fmadds, 1, 1, 0xB810000000000000, 0, 0xB810000000000000, IfExact},
    {Op::fmadd, kLargest, kSign | kLargest, kInfinity, 0, kInfinity, Always},                                    // a finite product is not infinite because no double holds it
    {Op::fmadd, 0x7FFA000000000000, 0xFFF4000000000000, 0, 0, 0x7FFA000000000000, IfExact},                      // the first NaN in the order A, B, C
    {Op::fmadd, 0, 0xFFF4000000000000, 0x7FFA000000000000, 0, 0x7FFA000000000000, IfExact},
    {Op::fmadd, 0x7FFA000000000000, 0, 0xFFF4000000000000, 0, 0x7FFA000000000000, IfExact},
    {Op::fnmadd, 0, 0xFFF4000000000000, 0x7FFA000000000000, 0, 0x7FFA000000000000, IfExact},                     // whose sign stays
    {Op::fadd, 0x7FFA000000000000, 0, 0xFFF4000000000000, 0, 0x7FFA000000000000, IfExact},
    {Op::fmul, 0, kInfinity, 0, 0, kDefaultNaN, IfExact},                                                        // and an invalid operation gives a positive one
};

struct Pair { uint64_t in, out; };
const Pair kFres[] = {                                                  // by bits of singles: ppc750cl.s
    {0x40000000, 0x3EFFF800}, {0xC0000000, 0xBEFFF800}, {0x7F7FFFFF, 0x00200020}, {0xFF7FFFFF, 0x80200020}, {0x00000001, 0x7F7FFFFF}, {0x80000001, 0xFF7FFFFF},
    {0x001FFFFF, 0x7F7FFFFF}, {0x801FFFFF, 0xFF7FFFFF}, {0x00200000, 0x7F7FF800}, {0x80200000, 0xFF7FF800}, {0x00000000, 0x7F800000}, {0x80000000, 0xFF800000},
    {0x7F800000, 0x00000000}, {0xFF800000, 0x80000000}, {0x7FD00000, 0x7FD00000}, {0xFFA00000, 0xFFE00000}};
const Pair kFrsqrte[] = {                                               // ppc750cl.s
    {0x4000000000000000, 0x3FE69FA000000000}, {0x4010000000000000, 0x3FDFFE8000000000}, {0x7FEFFFFFFFFFFFFF, 0x1FF000082C000000}, {0x0000000000000001, 0x617FFE8000000000},
    {0, kInfinity}, {kSign, kInfinity | kSign}, {kInfinity, 0}, {kInfinity | kSign, kDefaultNaN}, {0xC000000000000000, kDefaultNaN}, {0x7FFA000000000000, 0x7FFA000000000000},
    {0xFFF4000000000000, 0xFFFC000000000000}};
const Pair kFresCell[] = {                                              // rexglue-sdk; the last three cell-ppu.s
    {0x000F550000000000, 0x7FF0000000000000}, {0x8008000000000000, 0xFFF0000000000000}, {0x40035EA000000000, 0x3FDA800000000000}, {0x4002C3108FD266F7, 0x3FDB380000000000},
    {0x3FF9B8B01EB921FB, 0x3FE3F00000000000}, {0x3FFB8C31B9DFF6EF, 0x3FE2900000000000}, {0x4005C00000000004, 0x3FD7780000000000}, {0x3FF4000000000800, 0x3FE9800000000000},
    {0x3FF09D6000000000, 0x3FEEEA0000000000}, {0x40002CF000000000, 0x3FDFA10000000000}, {0x3FF12C5000000000, 0x3FEDC80000000000}, {0x4001354000000000, 0x3FDDC80000000000},
    {0x3FF774E000000000, 0x3FE5D80000000000}, {0x400E400000000000, 0x3FD0E00000000000}, {0xB7E8000000000000, 0xFFF0000000000000}, {0xB7F0000000000000, 0xC7EFE00000000000},
    {0xB7F8000000000000, 0xC7E5400000000000}, {0xBFF0000000000000, 0xBFEFE00000000000}, {0xC940000000000000, 0xB69FE00000000000}, {0xC948000000000000, 0xB695400000000000},
    {0xC950000000000000, 0x8000000000000000}, {0x3FFFE00000000000, 0x3FE0000000000000}, {0, kInfinity}, {kInfinity | kSign, kSign}, {0xFFF4000000000000, 0xFFFC000000000000}};
const Pair kFrsqrteCell[] = {                                           // the same
    {0x00088C0000000000, 0x5FE6000000000000}, {0x0001DF0000000000, 0x5FF8000000000000}, {0x0000EB0000000000, 0x6001000000000000}, {0x0004320000000000, 0x5FEF100000000000},
    {0x0000620000000000, 0x6009800000000000}, {0x8008000000000000, 0x7FF8000000000000}, {0x3FFE5E6000000000, 0x3FE7000000000000}, {0x4001EE5000000000, 0x3FE6000000000000},
    {0x4005D42000000000, 0x3FE3C00000000000}, {0x3FF40C2C4D212F2A, 0x3FEC000000000000}, {0x4008461000000000, 0x3FE2000000000000}, {0x37FC800000000000, 0x43E8000000000000},
    {0x4947B00000000000, 0x3B43000000000000}, {0x400E6FF000000000, 0x3FE0800000000000}, {0xBFF0000000000000, 0x7FF8000000000000}, {0, kInfinity}, {kSign, kInfinity | kSign},
    {kInfinity, 0}, {0x7FFA000000000000, 0x7FFA000000000000}};

void check(const char* what, uint64_t in, uint64_t found, uint64_t expected) {
    ++nue_test::checks();
    if (found == expected) return;
    ++nue_test::failures();
    std::printf("  FAIL %s(%llx) is %llx, not %llx\n", what, (unsigned long long)in, (unsigned long long)found, (unsigned long long)expected);
}
uint64_t call(Guest& g, uint32_t address, uint64_t f1) {
    g.ctx.f1.u64 = f1;
    g.ctx.f3.u64 = noise();
    g.call(address);
    return g.ctx.f3.u64;
}
}  // namespace

void known_results() {
    Guest& g = guest();
    int tried = 0;
    for (const Known& k : kKnown) {
        if (k.when != Always && (!kExact || (k.when == IfExactOn750 && kCell) || (k.when == IfExactOnCell && !kCell))) continue;
        ++tried;
        const bool factor = k.op == Op::fmuls || k.op == Op::fmul, three = !factor && k.op != Op::fadds && k.op != Op::fadd && k.op != Op::fdivs;
        const uint32_t word = three ? tool::encode(k.op, {3, 4, 5, 6}) : tool::encode(k.op, {3, 4, 5});
        const auto at = std::find(g.list.words.begin(), g.list.words.end(), word);
        CHECK(at != g.list.words.end());
        if (at == g.list.words.end()) continue;
        Floats before;
        before.fpscr = k.mode;
        before.f[4][0] = k.a;
        before.f[5][0] = factor || three ? k.c : k.b;
        before.f[6][0] = k.b;
        Floats expected = before;
        expected.f[3][0] = k.result;
        const bool single = k.op != Op::fadd && k.op != Op::fmul && k.op != Op::fmadd && k.op != Op::fnmadd;
        if (single && !kCell) expected.f[3][1] = k.result;
        put(g.ctx, before);
        const tool::Insn i = tool::decode(word, float_function(size_t(at - g.list.words.begin())), tool::profile(kCpu));
        g.call(i.address);
        ++nue_test::checks();
        if (const Floats found = get(g.ctx); !same(expected, found, 3, Match::Bits)) report(i, before, expected, found);
    }
    rest_mode();
    CHECK(tried > (kExact ? 25 : 7));

    if (kCell) {
        for (const Pair& p : kFresCell) check("fres", p.in, call(g, g.at("fres"), p.in), p.out);
        for (const Pair& p : kFrsqrteCell) check("frsqrte", p.in, call(g, g.at("frsqrte"), p.in), p.out);
    } else {
        for (const Pair& p : kFres) check("fres", p.in, ppc_to_single(ppc_double(call(g, g.at("fres"), ppc_bits(ppc_from_single(uint32_t(p.in)))))), p.out);
        for (const Pair& p : kFrsqrte) check("frsqrte", p.in, call(g, g.at("frsqrte"), p.in), p.out);
    }
}

}  // namespace nue::legacy::ppc::test
