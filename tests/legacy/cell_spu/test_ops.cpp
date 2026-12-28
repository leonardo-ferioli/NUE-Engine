// Every instruction that computes against the scalar reference, over edges, all numbers an instruction can carry, and registers at random. And that these operands would tell one
// instruction from any other.
#include "nue_test.h"
#include "reference_cases.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#if defined(__FMA__) && defined(__x86_64__)
#include <cpuid.h>
#endif

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
SPURegister words(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { SPURegister r; r.u32[3] = a, r.u32[2] = b, r.u32[1] = c, r.u32[0] = d; return r; }

std::vector<SPURegister> edges(const Case& c) {
    if (is_double(c)) {
        const uint64_t values[] = {0, 0x8000000000000000ull, 1, 0x800FFFFFFFFFFFFFull, 0x0010000000000000ull, 0x8010000000000001ull, 0x3FF0000000000000ull, 0xBFF0000000000000ull,
                                   0x3FF0000000000001ull, 0x3FEFFFFFFFFFFFFFull, 0x7FEFFFFFFFFFFFFFull, 0xFFEFFFFFFFFFFFFFull, 0x7FF0000000000000ull, 0xFFF0000000000000ull, 0x7FF8000000000000ull,
                                   0x7FF0000000000001ull, 0x47EFFFFFE0000000ull, 0x47EFFFFFF0000000ull, 0x380FFFFFFFFFFFFFull, 0x3690000000000000ull, 0x3CA0000000000000ull, 0x3FF8000000000000ull};
        std::vector<SPURegister> all;
        for (size_t n = 0; n < std::size(values); ++n) { SPURegister r; r.u64[1] = values[n], r.u64[0] = values[(n * 7 + 3) % std::size(values)]; all.push_back(r); }
        return all;
    }
    if (is_single(c)) {
        const uint32_t values[] = {0, 0x80000000, 1, 0x807FFFFF, 0x00800000, 0x80800001, 0x3F800000, 0xBF800000, 0x3F800001, 0x3F7FFFFF, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000,
                                   0x7FFFFFFF, 0xFFFFFFFF, 0x33800000, 0xB3000000, 0x4B000000, 0x4B7FFFFF, 0x4F000000, 0xCF000000, 0x4F7FFFFF, 0x4F800000, 0x40490FDB, 0x5F000001, 0x1FFFFFFF};
        std::vector<SPURegister> all;
        const size_t n = std::size(values);
        for (size_t k = 0; k < n; ++k) all.push_back(words(values[k], values[(k * 5 + 1) % n], values[(k * 9 + 4) % n], values[(k * 13 + 7) % n]));
        return all;
    }
    std::vector<SPURegister> all = {
        words(0, 0, 0, 0), words(~0u, ~0u, ~0u, ~0u), words(0x80000000, 0x7FFFFFFF, 0x80008000, 0x7FFF7FFF), words(0x00010203, 0x04050607, 0x08090A0B, 0x0C0D0E0F),
        words(0x10111213, 0x14151617, 0x18191A1B, 0x1C1D1E1F), words(0x80808080, 0x7F7F7F7F, 0x01010101, 0xFEFEFEFE), words(0x80C0E0FF, 0xBFDF9F7F, 0xC1E1A161, 0x20406000),
        words(1, 2, 0xFFFF, 0x10000), words(0x8001, 0xFFFF8000, 0x7FFF8000, 0x80007FFF), words(0x55555555, 0xAAAAAAAA, 0x33CC33CC, 0x0FF00FF0)};
    for (uint32_t n = 0; n < 72; n += 1) all.push_back(words(n, 0u - n, n << 16 | (n + 8), (0u - n) << 16 | (n ^ 31)));          // counts
    return all;
}

// Three registers at random. What is equal, or cancels, never comes by chance: in some rows b is a again but for a few bits, signs among them, and in some a has the number of the
// instruction in it, as a word, as halfwords or as bytes.
struct Row { SPURegister a, b, t; };
Row at_random(Random& random, bool singles, bool doubles, uint32_t k, int32_t imm) {
    Row r{random.register_of(singles, doubles), random.register_of(singles, doubles), random.register_of(singles, doubles)};
    if (k % 4 == 1) for (int w = 0; w < 4; ++w) if (random.below(2)) r.b.u32[w] = r.a.u32[w] ^ (singles ? random.below(2) << 31 | random.below(3) : random.below(2));
    if (k % 4 == 2 && doubles) for (int h = 0; h < 2; ++h) r.b.u64[h] = r.a.u64[h] ^ uint64_t(random.below(2)) << 63 ^ random.below(5);
    if (k % 4 == 3 && !singles && !doubles) {
        const uint32_t as[4] = {uint32_t(imm), (uint32_t(imm) & 0xFFFF) * 0x10001u, (uint32_t(imm) & 0xFF) * 0x01010101u, random.integer()};
        for (uint32_t& w : r.a.u32) w = as[random.below(4)] ^ (random.below(3) ? 0 : 1u << random.below(32));
    }
    return r;
}

void against_the_reference(const std::vector<Case>& all, uint32_t rows) {
    const uint32_t before = spu_host_mode_enter();
    for (const Case& c : all) {
        Random random(uint64_t(c.op) * 0x10001 + 77);
        const std::vector<SPURegister> e = edges(c);
        const std::vector<int32_t> n = numbers(c);
        const int in = operands(c);
        int wrong = 0, said = 0;
        SPURegister fpscr{};
        const auto row = [&](const SPURegister& a, const SPURegister& b, const SPURegister& t, int32_t imm) {
            if (has_fpscr(c)) fpscr = random.below(4) ? words(random.below(4) << 10 | random.below(4) << 8, 0, 0, 0) : random.register_of(false, false);
            wrong += !agrees(c, a, b, t, imm, fpscr, said);
        };
        // edges with edges
        for (const SPURegister& a : e) for (const int32_t imm : n) if (n.size() == 1 || &a - e.data() < 24) row(a, a, a, imm);
        if (in >= 2) for (const SPURegister& a : e) for (const SPURegister& b : e) row(a, b, b, 0);
        if (in >= 3) for (const SPURegister& a : e) for (const SPURegister& b : e) for (size_t k = 0; k < 4; ++k) row(a, b, e[random.below(uint32_t(e.size()))], 0);
        // at random
        for (uint32_t k = 0; k < rows; ++k) {
            const int32_t imm = n[random.below(uint32_t(n.size()))];
            const Row r = at_random(random, is_single(c), is_double(c), k, imm);
            row(r.a, r.b, r.t, imm);
        }
        nue_test::checks() += 1;
        if (wrong) { ++nue_test::failures(); std::printf("  FAIL %s: %d rows differ\n", c.name(), wrong); }
    }
    spu_host_mode_leave(before);
}
}  // namespace

TEST_CASE(all_of_them) {
    size_t computing = 0;
    for (size_t n = 1; n < isa::kOps; ++n) {
        const uint16_t uses = isa::info(isa::Op(n)).uses;
        const bool elsewhere = uses & (isa::kLoads | isa::kStores | isa::kBranches);
        if (((uses & isa::kWritesT) && !elsewhere) || isa::Op(n) == isa::Op::fscrwr) ++computing;
    }
    CHECK_EQ(cases().size() + 3, computing);                            // but mfspr, rdch and rchcnt
    std::printf("  %zu instructions that compute\n", cases().size());
}

TEST_CASE(against_reference) { against_the_reference(cases(), 20000); }
TEST_CASE(exact_forms) { against_the_reference(exact_cases(), 20000); }
TEST_CASE(with_flags) { against_the_reference(noting_cases(), 20000); against_the_reference(exact_noting_cases(), 20000); }

// Without the SPU's state in the host: everything that says it does not need it.
TEST_CASE(any_state_of_the_host) {
    int wrong = 0, said = 0;
    std::vector<Case> all = exact_cases();
    for (const Case& c : exact_noting_cases()) all.push_back(c);
    for (const Case& c : cases()) {
        bool fast = false;
        for (const Case& x : exact_cases()) fast |= x.op == c.op;
        if (!fast) all.push_back(c);
    }
    for (const Case& c : all) {
        Random random(5);
        const std::vector<int32_t> n = numbers(c);
        for (int k = 0; k < 500; ++k) {
            const SPURegister a = random.register_of(is_single(c), is_double(c)), b = random.register_of(is_single(c), is_double(c)), t = random.register_of(is_single(c), is_double(c));
            wrong += !agrees(c, a, b, t, n[random.below(uint32_t(n.size()))], SPURegister{}, said);
        }
    }
    CHECK_EQ(wrong, 0);
}

// The results of all instructions over one set of operands. Two with the same results could be taken for one another in the tests above without anybody noticing.
TEST_CASE(told_apart) {
    std::map<uint64_t, const char*> seen;
    for (const Case& c : cases()) {
        if (c.op == isa::Op::fscrwr) continue;
        Random random(99);
        const std::vector<int32_t> n = numbers(c);
        uint64_t digest = 0xCBF29CE484222325ull;
        for (uint32_t k = 0; k < 600; ++k) {
            const int32_t imm = n[size_t(k) * 37 % n.size()];
            const auto [a, b, t] = at_random(random, k % 3 == 1, k % 3 == 2, k, imm);
            SPURegister f = random.register_of(false, false);
            Quad r, qf = reference::quad(f);
            c.want(r, qf, reference::quad(a), reference::quad(b), reference::quad(t), imm);
            for (const uint8_t x : r.b) digest = (digest ^ x) * 0x100000001B3ull;
        }
        const auto [at, fresh] = seen.emplace(digest, c.name());
        CHECK(fresh);
        if (!fresh) std::printf("  %s and %s give the same\n", at->second, c.name());
    }
}

// 1 / x and 1 / sqrt(x) are good to 12 bits after fi: each entry of the tables at both ends of its interval and between.
TEST_CASE(estimates) {
    double worst = 0, worst_root = 0;
    for (uint32_t k = 0; k < 64; ++k) for (uint32_t low = 0; low <= 0x3FFFF; low += low < 16 || low > 0x3FFE0 ? 1 : 997) {
        const uint32_t bits = 0x3F000000u + (k << 18 | low);            // 0.5 to 2: both halves of the table of roots, the other one twice
        const SPURegister x = words(bits, bits, bits, bits);
        float v, r, q;
        std::memcpy(&v, &bits, 4);
        const uint32_t a = spu_word(spu_fi(x, spu_frest(x)), 0), b = spu_word(spu_fi(x, spu_frsqest(x)), 0);
        std::memcpy(&r, &a, 4), std::memcpy(&q, &b, 4);
        const double e = double(r) * v - 1, s = double(q) * q * v - 1;
        worst = std::max(worst, e < 0 ? -e : e), worst_root = std::max(worst_root, (s < 0 ? -s : s) / 2);
    }
    std::printf("  worst: 1/x 2^-%.2f, 1/sqrt(x) 2^-%.2f\n", -std::log2(worst), -std::log2(worst_root));
    CHECK(worst < 1.0 / 4096);
    CHECK(worst_root < 1.0 / 4096);
}

// A function that is wrong does not go unnoticed: the comparison itself.
TEST_CASE(a_wrong_one_is_seen) {
    Case c = case_of(isa::Op::fa);
    c.want = case_of(isa::Op::fs).want;
    const SPURegister one = words(0x3F800000, 0, 0, 0), zero = words(0, 0, 0, 0), sum = words(0, 0, 0, 0x3F800000);
    int said = 5;                                                       // without a word
    CHECK(agrees(c, one, zero, zero, 0, zero, said));                   // 1 + 0 is 1 - 0
    CHECK(!agrees(c, one, one, zero, 0, zero, said));
    CHECK(!agrees(c, zero, sum, zero, 0, zero, said));                  // in the last word only
    c = case_of(isa::Op::dfm);
    c.want = [](Quad& r, Quad&, const Quad& a, const Quad& b, const Quad&, int32_t) { Quad f; r = reference::dfm(a, b, f); };
    CHECK(agrees(c, words(0x3FF00000, 0, 0, 0), words(0x3FF00000, 0, 0, 0), zero, 0, zero, said));
    CHECK(!agrees(c, words(0, 1, 0, 0), zero, zero, 0, zero, said));    // the same result, but a flag of FPSCR is missing
}

TEST_MAIN_BEGIN
#if defined(__FMA__) && defined(__x86_64__)
unsigned a, b, c, d;
if (!__get_cpuid(1, &a, &b, &c, &d) || (c & (1u << 12 | 1u << 27 | 1u << 28)) != (1u << 12 | 1u << 27 | 1u << 28)) return std::puts("this processor has no fused instructions"), 77;
#endif
RUN(all_of_them);
RUN(against_reference);
RUN(exact_forms);
RUN(with_flags);
RUN(any_state_of_the_host);
RUN(told_apart);
RUN(a_wrong_one_is_seen);
RUN(estimates);
TEST_MAIN_END
