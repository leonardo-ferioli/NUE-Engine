// The guest of these tests: the functions of words.hpp, and some as a compiler writes them.
#include "a64/float/inputs.hpp"
#include "a64/float/words.hpp"
#include "a64_asm.hpp"
#include "nue_legacy/arm/a64/context.h"
#include "nue_legacy/arm/program.hpp"

#include <bit>
#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

namespace {

enum One : uint32_t { Move, Abs, Neg, Sqrt };
enum Two : uint32_t { Mul, Div, Add, Sub, Max, Min, MaxNumber, MinNumber };
enum Condition : uint32_t { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE };

struct Float {                                                               // the size is 0 for single and 1 for double
    A64Asm& a;
    void one(uint32_t size, One op, uint32_t d, uint32_t n) { a.word(0x1E204000 | size << 22 | op << 15 | n << 5 | d); }
    void two(uint32_t size, Two op, uint32_t d, uint32_t n, uint32_t m) { a.word(0x1E200800 | size << 22 | m << 16 | op << 12 | n << 5 | d); }
    void madd(uint32_t size, uint32_t d, uint32_t n, uint32_t m, uint32_t add) { a.word(0x1F000000 | size << 22 | m << 16 | add << 10 | n << 5 | d); }
    void msub(uint32_t size, uint32_t d, uint32_t n, uint32_t m, uint32_t from) { a.word(0x1F008000 | size << 22 | m << 16 | from << 10 | n << 5 | d); }
    void cmp(uint32_t size, uint32_t n, uint32_t m) { a.word(0x1E202000 | size << 22 | m << 16 | n << 5); }
    void cmpe(uint32_t size, uint32_t n, uint32_t m) { a.word(0x1E202010 | size << 22 | m << 16 | n << 5); }
    void select(uint32_t size, uint32_t d, uint32_t n, uint32_t m, Condition cond) { a.word(0x1E200C00 | size << 22 | m << 16 | cond << 12 | n << 5 | d); }
    void number(uint32_t size, uint32_t d, uint32_t bits) { a.word(0x1E201000 | size << 22 | bits << 13 | d); }
};

void hand_written(A64Asm& a) {
    Float f{a};
    a.label("distance");                                                    // of (s0, s1) and (s2, s3)
    f.two(0, Sub, 0, 0, 2);
    f.two(0, Sub, 1, 1, 3);
    f.two(0, Mul, 0, 0, 0);
    f.madd(0, 0, 1, 1, 0);
    f.one(0, Sqrt, 0, 0);
    a.ret();
    a.label("lerp");                                                        // s0 + (s1 - s0) * s2
    f.two(0, Sub, 1, 1, 0);
    f.madd(0, 0, 1, 2, 0);
    a.ret();
    a.label("lerp_double");
    f.two(1, Sub, 1, 1, 0);
    f.madd(1, 0, 1, 2, 0);
    a.ret();
    a.label("classify");                                                    // 0 below d1, 1 between, 2 above d2, 3 no number
    f.cmp(1, 0, 0);
    a.b_cond("no_number", VS);
    f.cmpe(1, 0, 1);
    a.b_cond("below", MI);
    f.cmpe(1, 0, 2);
    a.b_cond("above", GT);
    a.movz(0, 1);
    a.ret();
    a.label("below");
    a.movz(0, 0);
    a.ret();
    a.label("above");
    a.movz(0, 2);
    a.ret();
    a.label("no_number");
    a.movz(0, 3);
    a.ret();
    a.label("conditions");                                                  // bit n: condition n holds for s0 against s1, once as a number and once as a branch
    a.movz(2, 0);
    a.movz(4, 1);
    f.cmp(0, 0, 1);
    for (uint32_t cond = 0; cond < 14; ++cond) {
        const std::string past = "past" + std::to_string(cond);
        a.cset(3, cond);
        a.add_lsl(2, 2, 3, cond);
        a.b_cond(past, cond ^ 1);
        a.add_lsl(2, 2, 4, cond + 16);
        a.label(past);
    }
    a.mov(0, 2);
    a.ret();
    a.label("smaller");                                                     // of two doubles by a branch, as `a < b ? a : b` is without -ffast-math
    f.cmpe(1, 0, 1);
    a.b_cond("smaller_end", MI);
    f.one(1, Move, 0, 1);
    a.label("smaller_end");
    a.ret();
    a.label("scaled");                                                      // int(w0 * s0)
    a.word(0x1E220001);                                                     // scvtf s1, w0
    f.two(0, Mul, 0, 1, 0);
    a.word(0x1E380000);                                                     // fcvtzs w0, s0
    a.ret();
    a.label("average");                                                     // of x1 singles at x0
    a.word(0x1E2703E0);                                                     // fmov s0, wzr
    a.mov(2, 1);
    a.cbz(1, "average_end");
    a.label("average_loop");
    a.word(0xBC404401);                                                     // ldr s1, [x0], #4
    f.two(0, Add, 0, 0, 1);
    a.subs(1, 1, 1);
    a.b_cond("average_loop", NE);
    a.word(0x9E230041);                                                     // ucvtf s1, x2
    f.two(0, Div, 0, 0, 1);
    a.label("average_end");
    a.ret();
    a.label("sine");                                                        // of d0 from -1 to 1, by Horner's rule: constants from memory of the function, fused steps
    f.two(1, Mul, 1, 0, 0);
    for (uint32_t k = 2; k < 8; ++k) a.ldr_lit(0x04000000 | k, "sine" + std::to_string(k));                             // into d2 to d7: one more bit than for x2 to x7
    f.madd(1, 6, 7, 1, 6);
    for (uint32_t k = 5; k >= 2; --k) f.madd(1, 6, 6, 1, k);
    f.two(1, Mul, 6, 6, 1);
    f.madd(1, 0, 6, 0, 0);
    a.ret();
    for (uint32_t k = 2; k < 8; ++k) {
        a.label("sine" + std::to_string(k));
        const uint64_t bits = std::bit_cast<uint64_t>(float_test::kSine[k - 2]);
        a.word(uint32_t(bits));
        a.word(uint32_t(bits >> 32));
    }
    a.label("modes");                                                       // d0 / d1 as FPCR is, as x0 says, and as it was: d0, d1, d2
    a.mrs(9, kFpcr);
    f.two(1, Div, 2, 0, 1);
    a.msr(kFpcr, 0);
    f.two(1, Div, 3, 0, 1);
    a.msr(kFpcr, 9);
    f.two(1, Div, 4, 0, 1);
    f.one(1, Move, 0, 2);
    f.one(1, Move, 1, 3);
    f.one(1, Move, 2, 4);
    a.ret();
    a.label("third");                                                       // 1.0 / 3.0 the same way: nothing here comes from outside
    a.mrs(9, kFpcr);
    f.number(1, 5, 0x70);
    f.number(1, 6, 0x08);
    f.two(1, Div, 2, 5, 6);
    a.msr(kFpcr, 0);
    f.two(1, Div, 1, 5, 6);
    a.msr(kFpcr, 9);
    f.one(1, Move, 0, 2);
    a.ret();
    a.label("series");                                                      // x0 times: d0 = ((d0 + d1) / d2 - d3) * d4
    f.two(1, Add, 0, 0, 1);
    f.two(1, Div, 0, 0, 2);
    f.two(1, Sub, 0, 0, 3);
    f.two(1, Mul, 0, 0, 4);
    a.subs(0, 0, 1);
    a.b_cond("series", NE);
    a.ret();
    a.label("fused_series");                                                // x0 times: d0 = d0 * d1 + d2
    f.madd(1, 0, 0, 1, 2);
    a.subs(0, 0, 1);
    a.b_cond("fused_series", NE);
    a.ret();
    a.label("end");
}

void put(std::vector<uint8_t>& to, uint32_t word) { for (uint32_t i = 0; i < 4; ++i) to.push_back(uint8_t(word >> (8 * i))); }

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Program p;
    p.name = "guest";
    p.isa = Isa::A64;
    p.relocatable = true;
    p.id = {6, 4, 15};
    std::vector<uint8_t> text(float_test::kFirst);
    const auto function = [&](const std::vector<uint32_t>& words) {
        p.functions.push_back({text.size(), words.size() * 4 + 4, "", false});
        for (const uint32_t word : words) put(text, word);
        put(text, float_test::kRet);
    };
    for (const uint32_t word : float_test::words()) function({word});
    if (text.size() > float_test::kSequences) return std::fprintf(stderr, "the words reach to %zx\n", text.size()), 1;
    text.resize(float_test::kSequences);
    for (const std::vector<uint32_t>& words : float_test::sequences<float_test::Random>()) function(words);
    if (text.size() > float_test::kHand) return std::fprintf(stderr, "the sequences reach to %zx\n", text.size()), 1;
    text.resize(float_test::kHand);
    A64Asm a(float_test::kHand);
    hand_written(a);
    const std::vector<uint8_t> hand = a.finish();
    text.insert(text.end(), hand.begin(), hand.end());
    for (const char* name : {"distance", "lerp", "lerp_double", "classify", "conditions", "smaller", "scaled", "average", "sine", "modes", "third", "series", "fused_series"}) p.functions.push_back({a.offset(name), 0, name, false});
    p.functions.push_back({a.offset("end"), 4, "end", false});                                      // where the last of them stops
    put(text, float_test::kRet);
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.size = (text.size() + 0xFFF) & ~size_t(0xFFF);
    s.bytes = std::move(text);
    p.segments.push_back(std::move(s));
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
