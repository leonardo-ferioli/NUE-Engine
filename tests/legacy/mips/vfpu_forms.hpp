// The instructions of the PSP's vector unit that calculate, in every size they have: one list for the maker of the guest (make_vfpu.cpp), the test that runs it (test_vfpu.cpp) and the test of the text
// (test_vfpu_emit.cpp). The random numbers, loads, moves and branches have a guest of their own (make_vfpu_flow.cpp).
//
// Each form is a function of the guest that takes a block of memory in a0 and does the instruction several times with vd in matrix 0, vs in matrix 1 and vt in matrix 2:
//   run 0          with the prefixes that the block holds, which mtvc puts into the control registers: nobody knows them when the code is written
//   runs 1 to 3    with the prefixes of kFolded, set by vpfxs, vpfxt and vpfxd right before the instruction. Only the first form of each name
//   run 4          without prefixes, with the rows of the matrices in the place of the columns, and the result over the first operand. Also only the first form of each name
// A vzero.s before each of the last four uses up whatever prefix could be waiting, so that the recompiler knows all of them.
#pragma once

#include "mips/asm/vfpu.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vfpu_guest {

using nue::legacy::mips::test::Assembler;

// ---- the block, in bytes from a0: matrices column by column, then what the runs leave
inline constexpr uint32_t kD = 0, kS = 64, kT = 128, kPrefixes = 192, kConditions = 204, kResults = 256, kResultSize = 80, kRuns = 5;
// A result: a matrix, the conditions and the three prefix registers
inline constexpr uint32_t kAfterConditions = 64, kAfterPrefixes = 68;

struct Prefixes { uint32_t s, t, d; };
namespace asm_ = nue::legacy::mips::test::vfpu;
inline constexpr Prefixes kFolded[3] = {
    {asm_::source(asm_::Y, asm_::minus(asm_::X), asm_::absolute(asm_::Z), asm_::minus(asm_::absolute(asm_::W))), asm_::source(asm_::X, asm_::X, asm_::minus(asm_::Y), asm_::third),
     asm_::destination(asm_::whole, asm_::masked, asm_::unit, asm_::both_signs)},
    {asm_::source(asm_::minus(asm_::two), asm_::W, asm_::X, asm_::nought), 0xE4, asm_::destination(asm_::unit, asm_::whole, asm_::whole, asm_::masked)},                                  // a lane that a pair does not have
    {0xE4, asm_::source(asm_::minus(asm_::X), asm_::half, asm_::absolute(asm_::Y), asm_::minus(asm_::sixth)), asm_::destination(asm_::masked, asm_::both_signs, asm_::masked, asm_::whole)},
};

struct Form {
    std::string name;                                            // vadd_t: as the decoder writes it, with _ for the point
    std::string op;                                              // vadd
    unsigned n;                                                  // of the name
    int extra;                                                   // what else is in the word: a condition, a scale, the number of a constant, the places of vrot, the exponent of vwbn, an immediate
    unsigned lanes, vectors;                                     // of the result. 0: it has none (vcmp)
    std::function<void(Assembler&, unsigned vd, unsigned vs, unsigned vt)> append;
    bool first;                                                  // of its name
    std::string function() const { return first ? name : name + "_" + std::to_string(unsigned(extra) & 0xFFFF); }
};

inline std::vector<Form> forms() {
    using namespace nue::legacy::mips::test::vfpu;
    static constexpr const char* size_name[5] = {"", "_s", "_p", "_t", "_q"};
    std::vector<Form> list;
    std::string before;
    const auto add = [&](const std::string& op, unsigned n, int extra, unsigned lanes, unsigned vectors, std::function<void(Assembler&, unsigned, unsigned, unsigned)> append, const char* shown = nullptr) {
        const std::string name = (shown ? std::string(shown) : op) + size_name[n];
        list.push_back({name, op, n, extra, lanes, vectors, std::move(append), name != before});
        before = name;
    };

    // ---- two operands. from, to: the sizes; result: 0 for as many lanes as the operands have
    using Three = void (*)(Assembler&, unsigned, unsigned, unsigned, unsigned);
    const struct { const char* op; Three append; unsigned from, to, result; } threes[] = {
        {"vadd", vadd, 1, 4, 0}, {"vsub", vsub, 1, 4, 0}, {"vsbn", vsbn, 1, 1, 0}, {"vdiv", vdiv, 1, 4, 0}, {"vmul", vmul, 1, 4, 0}, {"vdot", vdot, 2, 4, 1}, {"vscl", vscl, 2, 4, 0}, {"vhdp", vhdp, 2, 4, 1},
        {"vcrs", vcrs, 3, 3, 0}, {"vdet", vdet, 2, 2, 1}, {"vmin", vmin, 1, 4, 0}, {"vmax", vmax, 1, 4, 0}, {"vscmp", vscmp, 1, 4, 0}, {"vsge", vsge, 1, 4, 0}, {"vslt", vslt, 1, 4, 0},
        {"vcrsp", vcrsp, 3, 3, 0}, {"vqmul", vqmul, 4, 4, 0}};
    for (const auto& i : threes) for (unsigned n = i.from; n <= i.to; ++n) {
        const Three append = i.append;
        add(i.op, n, 0, i.result ? i.result : n, 1, [append, n](Assembler& a, unsigned vd, unsigned vs, unsigned vt) { append(a, n, vd, vs, vt); });
    }

    // ---- one operand. The result has n lanes, or the n here times `up` over `down`
    using Two = void (*)(Assembler&, unsigned, unsigned, unsigned);
    const struct { const char* op; Two append; unsigned sizes, up, down; } twos[] = {                                               // sizes: bit n for n lanes
        {"vmov", vmov, 30, 1, 1}, {"vabs", vabs, 30, 1, 1}, {"vneg", vneg, 30, 1, 1}, {"vsat0", vsat0, 30, 1, 1}, {"vsat1", vsat1, 30, 1, 1}, {"vrcp", vrcp, 30, 1, 1}, {"vrsq", vrsq, 30, 1, 1},
        {"vsin", vsin, 30, 1, 1}, {"vcos", vcos, 30, 1, 1}, {"vexp2", vexp2, 30, 1, 1}, {"vlog2", vlog2, 30, 1, 1}, {"vsqrt", vsqrt, 30, 1, 1}, {"vasin", vasin, 30, 1, 1}, {"vnrcp", vnrcp, 30, 1, 1},
        {"vnsin", vnsin, 30, 1, 1}, {"vrexp2", vrexp2, 30, 1, 1}, {"vocp", vocp, 30, 1, 1}, {"vsgn", vsgn, 30, 1, 1}, {"vsbz", vsbz, 2, 1, 1}, {"vlgb", vlgb, 2, 1, 1}, {"vf2h", vf2h, 20, 1, 2},
        {"vh2f", vh2f, 6, 2, 1}, {"vuc2ifs", vuc2ifs, 2, 4, 1}, {"vc2i", vc2i, 2, 4, 1}, {"vus2i", vus2i, 6, 2, 1}, {"vs2i", vs2i, 6, 2, 1}, {"vi2uc", vi2uc, 16, 1, 4}, {"vi2c", vi2c, 16, 1, 4},
        {"vi2us", vi2us, 20, 1, 2}, {"vi2s", vi2s, 20, 1, 2}, {"vsrt1", vsrt1, 16, 1, 1}, {"vsrt2", vsrt2, 16, 1, 1}, {"vsrt3", vsrt3, 16, 1, 1}, {"vsrt4", vsrt4, 16, 1, 1}, {"vbfy1", vbfy1, 20, 1, 1},
        {"vbfy2", vbfy2, 16, 1, 1}, {"vsocp", vsocp, 6, 2, 1}, {"vfad", vfad, 28, 1, 0}, {"vavg", vavg, 28, 1, 0}, {"vt4444", vt4444, 16, 1, 2}, {"vt5551", vt5551, 16, 1, 2}, {"vt5650", vt5650, 16, 1, 2}};
    for (const auto& i : twos) for (unsigned n = 1; n <= 4; ++n) {
        if (!(i.sizes >> n & 1)) continue;
        const Two append = i.append;
        add(i.op, n, 0, i.down ? n * i.up / i.down : 1, 1, [append, n](Assembler& a, unsigned vd, unsigned vs, unsigned) { append(a, n, vd, vs); });
    }

    // ---- no operand
    for (const unsigned n : {2u, 4u}) add("vidt", n, 0, n, 1, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vidt(a, n, vd); });
    for (unsigned n = 1; n <= 4; ++n) add("vzero", n, 0, n, 1, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vzero(a, n, vd); });
    for (unsigned n = 1; n <= 4; ++n) add("vone", n, 0, n, 1, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vone(a, n, vd); });
    for (unsigned n = 1; n <= 4; ++n) for (int k = n == 4 ? 0 : 7; k < (n == 4 ? 32 : 9); ++k) add("vcst", n, k, n, 1, [n, k](Assembler& a, unsigned vd, unsigned, unsigned) { vcst(a, n, vd, unsigned(k)); });
    for (const int k : {5, -1, 0, -32768, 32767}) add("viim", 1, k, 1, 1, [k](Assembler& a, unsigned vd, unsigned, unsigned) { viim(a, vd, k); });
    for (const int k : {0x3C00, 0xC100, 0x7C01, 0xFC00, 0x0001, 0x8000, 0x3555, 0x7BFF}) add("vfim", 1, k, 1, 1, [k](Assembler& a, unsigned vd, unsigned, unsigned) { vfim(a, vd, unsigned(k)); });

    // ---- something else in the word
    for (unsigned n = 1; n <= 4; ++n) for (const int c : {2, 0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}) add("vcmp", n, c, 0, 1, [n, c](Assembler& a, unsigned, unsigned vs, unsigned vt) { vcmp(a, n, Condition(c), vs, vt); });
    using Scaled = void (*)(Assembler&, unsigned, unsigned, unsigned, unsigned);
    const struct { const char* op; Scaled append; } scaled[] = {{"vf2in", vf2in}, {"vf2iz", vf2iz}, {"vf2iu", vf2iu}, {"vf2id", vf2id}, {"vi2f", vi2f}};
    for (const auto& i : scaled) for (unsigned n = 1; n <= 4; ++n) for (const int scale : {int(n) * 5 - 2, 0, 31}) {
        const Scaled append = i.append;
        add(i.op, n, scale, n, 1, [append, n, scale](Assembler& a, unsigned vd, unsigned vs, unsigned) { append(a, n, vd, vs, unsigned(scale)); });
    }
    for (const bool when : {true, false}) for (unsigned n = 1; n <= 4; ++n) for (int c = 0; c < 8; ++c) {
        if (n != 4 && c != 1 && c != 6) continue;
        const Scaled append = when ? vcmovt : vcmovf;
        add(when ? "vcmovt" : "vcmovf", n, c, n, 1, [append, n, c](Assembler& a, unsigned vd, unsigned vs, unsigned) { append(a, n, vd, vs, unsigned(c)); });
    }
    for (const int e : {127, 0, 255, 120, 131, 143}) add("vwbn", 1, e, 1, 1, [e](Assembler& a, unsigned vd, unsigned vs, unsigned) { vwbn(a, vd, vs, unsigned(e)); });
    for (unsigned n = 2; n <= 4; ++n) for (int k = 0; k < 32; ++k) {
        const int places = k ^ 4;                                                                                                   // the first one has the sine and the cosine in lanes of their own
        if ((places & 3) >= int(n) || (places >> 2 & 3) >= int(n)) continue;
        add("vrot", n, places, n, 1, [n, places](Assembler& a, unsigned vd, unsigned vs, unsigned) { vrot(a, n, vd, vs, unsigned(places)); });
    }

    // ---- matrices
    for (unsigned n = 2; n <= 4; ++n) {
        add("vmmul", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned vs, unsigned vt) { vmmul(a, n, vd, vs, vt); });
        add("vmscl", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned vs, unsigned vt) { vmscl(a, n, vd, vs, vt); });
        add("vmmov", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned vs, unsigned) { vmmov(a, n, vd, vs); });
        add("vmidt", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vmidt(a, n, vd); });
        add("vmzero", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vmzero(a, n, vd); });
        add("vmone", n, 0, n, n, [n](Assembler& a, unsigned vd, unsigned, unsigned) { vmone(a, n, vd); });
        const std::string digit = std::to_string(n);
        add("vtfm", n, 0, n, 1, [n](Assembler& a, unsigned vd, unsigned vs, unsigned vt) { vtfm(a, n, vd, vs, vt); }, ("vtfm" + digit).c_str());
        add("vhtfm", n, 0, n, 1, [n](Assembler& a, unsigned vd, unsigned vs, unsigned vt) { vhtfm(a, n, vd, vs, vt); }, ("vhtfm" + digit).c_str());
    }
    return list;
}

}  // namespace vfpu_guest
