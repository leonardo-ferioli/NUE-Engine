// What does not show in one instruction: the rounding mode changes between two that look alike to a compiler, denormal numbers follow the unit and FPSCR[NI], and lfs and
// stfs move the same bits whatever the host is set to.
#include "float/operands.hpp"

namespace nue::legacy::ppc::test {
namespace {
void set_word(Guest& g, uint32_t at, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(g.memory + at, &v, sizeof v); }
uint32_t word(const Guest& g, uint32_t at) { uint32_t v; std::memcpy(&v, g.memory + at, sizeof v); return __builtin_bswap32(v); }

// The word that a double with the value of a single is stored as, by the definition: sign, 8 bits of exponent, 23 of fraction.
uint32_t stored(uint64_t d) {
    const int e = int(d >> 52 & 0x7FF) - 896;
    const uint32_t sign = uint32_t(d >> 32) & 0x80000000u, fraction = uint32_t(d >> 29) & 0x7FFFFF;
    if (e == 0x7FF - 896) return sign | 0x7F800000u | fraction;
    if (e > 0) return sign | uint32_t(e & 0xFF) << 23 | fraction;
    return sign | (e < -22 ? 0 : (fraction | 0x800000u) >> (1 - e));
}

void singles_keep_their_bits(Guest& g) {
    const uint32_t copy = g.at("copy_single"), store = g.at("store_single");
    g.ctx.r4.u64 = 16;
    const auto one = [&](uint32_t w) {
        set_word(g, 16, w);
        set_word(g, 20, ~w);
        g.call(copy);
        CHECK_EQ(word(g, 20), w);
    };
    for (const uint32_t w : {0x00000000u, 0x80000000u, 0x00000001u, 0x807FFFFFu, 0x00400000u, 0x00800000u, 0x3F800000u, 0xC0490FDBu, 0x7F7FFFFFu, 0x7F800000u, 0xFF800000u,
                             0x7F800001u, 0xFFBFFFFFu, 0x7FC00000u, 0xFFFFFFFFu, 0x7FA00000u}) one(w);         // among them signalling NaNs
    for (int k = 0; k < 4000; ++k) one(uint32_t(noise() >> 13));
    for (int k = 0; k < 400; ++k) one(uint32_t(noise() >> 13) & 0x807FFFFFu);                                  // zeros and denormal singles
    // What no single holds is cut: these are not in the range in which the architecture leaves the result open.
    const auto cut = [&](uint64_t d) {
        g.ctx.f1.u64 = d;
        g.call(store);
        CHECK_EQ(word(g, 20), stored(d));
    };
    for (const uint64_t d : {0x3FF0000010000001ull, 0x3FF000001FFFFFFFull, 0xBFFFFFFFFFFFFFFFull, 0x380FFFFFFFFFFFFFull, 0x36AFFFFFFFFFFFFFull, 0x47EFFFFFFFFFFFFFull, 0x7FF0000020000001ull}) cut(d);
    for (int k = 0; k < 4000; ++k) cut((noise() & (kSign | kFraction)) | uint64_t(874 + noise() % 276) << 52);
}

void divisions(Guest& g) {
    for (const auto& [a, b] : {std::pair{0x3FF0000000000000ull, 0x4008000000000000ull}, std::pair{0xC000000000000000ull, 0x4008000000000000ull}, std::pair{0x3FF0000000000000ull, 0x401C000000000000ull}})
        for (int twice = 0; twice < 2; ++twice) {
            g.ctx.f1.u64 = a;
            g.ctx.f2.u64 = b;
            g.call(g.at("four_divisions"));
            const uint64_t found[4] = {g.ctx.f3.u64, g.ctx.f4.u64, g.ctx.f5.u64, g.ctx.f6.u64};
            CHECK(found[2] != found[3]);
            for (int mode = 0; mode < 4; ++mode) {
                Soft s;
                s.mode = mode;
                CHECK_EQ(found[mode], s.divide(a, b));
            }
            CHECK_EQ(ppc_read_fpscr(g.ctx) & 3, 0u);
        }
}

// The function of this instruction with f3 = f4 op f5.
uint64_t compute(Guest& g, tool::Op op, uint64_t a, uint64_t b) {
    const uint32_t word = tool::encode(op, {3, 4, 5});
    for (size_t n = 0; n < g.list.words.size(); ++n)
        if (g.list.words[n] == word) {
            g.ctx.f4.u64 = a;
            g.ctx.f5.u64 = b;
            g.call(float_function(n));
            return g.ctx.f3.u64;
        }
    CHECK(false);
    return 0;
}

constexpr uint64_t kSmallest = 0x0010000000000000, kHalf = 0x3FE0000000000000, kSmallestSingle = 0x3810000000000000;

void cell_units(Guest& g) {
    // The vector unit was at work: scalar code puts the host back before it computes, and moves do not care.
    using tool::Op;
    g.ctx.fpscr.enableFlushMode();
    singles_keep_their_bits(g);
    CHECK((PPCFPSCRRegister::getcsr() & PPCFPSCRRegister::kFlushMask) != 0);
    CHECK_EQ(compute(g, Op::fadd, 1, 2), 3u);
    CHECK_EQ(PPCFPSCRRegister::getcsr() & PPCFPSCRRegister::kFlushMask, 0u);
    g.ctx.fpscr.enableFlushMode();
    CHECK_EQ(compute(g, Op::fmuls, kSmallestSingle, kHalf), 0x3800000000000000ull);
    CHECK_EQ(PPCFPSCRRegister::getcsr() & PPCFPSCRRegister::kFlushMask, 0u);
}

void non_ieee_mode(Guest& g) {
    using tool::Op;
    ppc_write_fpscr(g.ctx, 0, ~0u);
    CHECK_EQ(compute(g, Op::fmul, kSmallest, kHalf), kSmallest >> 1);
    CHECK_EQ(compute(g, Op::fmuls, kSmallestSingle, kHalf), 0x3800000000000000ull);
    ppc_write_fpscr(g.ctx, 4, ~0u);
    singles_keep_their_bits(g);
    CHECK_EQ(compute(g, Op::fmul, kSmallest, kHalf), 0u);
    CHECK_EQ(compute(g, Op::fmul, kSmallest | kSign, kHalf), kSign);
    CHECK_EQ(compute(g, Op::fmuls, kSmallestSingle, kHalf), 0u);
    CHECK_EQ(compute(g, Op::fmuls, kSmallestSingle | kSign, kHalf), kSign);
    // Operands are not flushed.
    if (!kFlushesOperands) {
        CHECK_EQ(compute(g, Op::fmul, 1, 0x7FEFFFFFFFFFFFFFull), 0x3CCFFFFFFFFFFFFFull);
        CHECK_EQ(compute(g, Op::fadd, kSmallest, 1), kSmallest + 1);
    }
    // Rounding would bring this over the line, but what counts is what it was before.
    if (kExact) CHECK_EQ(compute(g, Op::fmuls, kSmallestSingle, 0x3FEFFFFFE0000000ull), 0u);
}

void thread_switch(Guest& g) {
    const uint32_t save = g.at("save_status"), load = g.at("load_status");
    g.ctx.r4.u64 = 16;
    const uint32_t mine = summed_up(0x92000000u | 0x86, kCell);         // with exceptions, VE, NI where there is one, and rounding up
    ppc_write_fpscr(g.ctx, mine, ~0u);
    g.call(save);
    CHECK_EQ(word(g, 24), kCell ? 0u : 0xFFF80000u);
    CHECK_EQ(word(g, 28), mine);
    rest_mode();
    g.call(load);
    CHECK_EQ(ppc_read_fpscr(g.ctx), mine);
    const uint32_t csr = PPCFPSCRRegister::getcsr();
    CHECK_EQ(csr & PPCFPSCRRegister::kRoundMask, PPCFPSCRRegister::kGuestToHost[2]);
    CHECK_EQ((csr & kPpcFlushResults) != 0, !kCell);
    rest_mode();
}
}  // namespace

void the_host_and_its_modes() {
    Guest& g = guest();
    rest_mode();
    divisions(g);
    singles_keep_their_bits(g);
    if (kCell) cell_units(g);
    else non_ieee_mode(g);
    rest_mode();
    thread_switch(g);
}

}  // namespace nue::legacy::ppc::test
