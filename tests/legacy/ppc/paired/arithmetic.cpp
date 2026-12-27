// Every instruction of list.hpp against the model: pairs and triples of edge values, a different one in each half, in the four rounding modes with and without FPSCR[NI],
// then numbers at random, and sums that show whether a single was rounded once.
#include "paired/harness.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::ppc::test {
namespace {
uint64_t g_runs, g_promised;

const std::vector<uint64_t> kSingles = {0, kSign, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF8000000000000, 0x4000000000000000, 0xC008000000000000,     // 0, 1, 1.5, 2, -3
    kInfinity, kInfinity | kSign, 0x7FFA000000000000, 0xFFF4000000000000,                                                                           // a quiet and a signalling NaN
    0x36A0000000000000, 0xB6A8000000000000, 0x380FFFFFC0000000, 0x3800000000000000, 0x3810000000000000, 0xB810000000000000,                         // denormal numbers, and the smallest that is not
    0x47EFFFFFE0000000, 0xC7EFFFFFE0000000, 0x47E0000000000000, 0x3FF0000020000000, 0x3FEFFFFFE0000000, 0x3FF5555560000000, 0x3FFFFFFFE0000000,     // the largest, and 24 bits
    0x4150000000000000, 0x3E70000000000000, 0xC170000020000000, 0x3CB0000000000000};
const std::vector<uint64_t> kFew = {0, kSign, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF8000000000000, kInfinity, kInfinity | kSign, 0x7FFA000000000000, 0xFFF4000000000000,
    0x36A0000000000000, 0xB810000000000000, 0x47EFFFFFE0000000, 0x3FF5555560000000, 0x3E70000000000000};
// What only a first half can hold.
const std::vector<uint64_t> kDoubles = {0x3FF5555555555555, 0x3FF5555555555556, 0x3FF0000010000000, 0xBFF0000010000001, 0x3FF000000FFFFFFF, 0x47EFFFFFF0000000, 0x47F0000000000000,
    0xC7F0000000000000, 0x7FEFFFFFFFFFFFFF, 0xFFEFFFFFFFFFFFFF, 0x0000000000000001, 0x800FFFFFFFFFFFFF, 0x0010000000000000, 0x3690000000000000, 0x3690000000000001, 0xB69FFFFFFFFFFFFF,
    0x36A0000000000001, 0x380FFFFFE0000000, 0x380FFFFFFFFFFFFF, 0x7FF8000012345678, 0xFFFFFFFFFFFFFFFF, 0x3FF5555558000000};

uint64_t random_single() {                                              // 24 bits, between 2^-20 and 2^20
    const uint64_t r = noise();
    return (r & kSign) | (1003 + (r >> 55 & 0xFF) % 41) << 52 | (r & 0x000FFFFFE0000000ull);
}
uint64_t some_single() { return noise() % 5 ? random_single() : kSingles[noise() % kSingles.size()]; }
uint64_t some_double() { return noise() % 3 ? random_single() | (noise() & 0x1FFFFFFF) : kDoubles[noise() % kDoubles.size()]; }

struct Operands { uint64_t a[2], c[2], b[2]; };

// An ARM64 host reads a denormal double as 0 while NI is on, which float/README.md says: such operands are left out there.
uint64_t for_host(uint64_t d, uint32_t fpscr) { return kFlushesOperands && fpscr & kPpcNi && is_denormal(d) ? d & kSign : d; }

void run(const tool::Insn& i, Floats& before, const Operands& o) {
    PairedGuest& g = guest();
    for (int h = 0; h < 2; ++h) {
        before.f[i.rc()][h] = for_host(o.c[h], before.fpscr);
        before.f[i.rb()][h] = for_host(o.b[h], before.fpscr);
        before.f[i.ra()][h] = for_host(o.a[h], before.fpscr);
    }
    before.cr = uint32_t(noise());
    Floats expected = before;
    PairModel model(expected, kExact, kFast);
    ++nue_test::checks();
    ++g_runs;
    if (!model.run(i)) { ++nue_test::failures(); std::printf("  the model does not know %s\n", text(i).c_str()); return; }
    if (kFast && (i.op == tool::Op::ps_res || i.op == tool::Op::ps_rsqrte)) model.match[0] = model.match[1] = Match::Nothing;       // rounding divisions: known.cpp
    g_promised += (model.match[0] != Match::Nothing) + (model.match[1] != Match::Nothing);
    put(g.ctx, before);
    g.call(i.address);
    const bool compares = i.op == tool::Op::ps_cmpu0 || i.op == tool::Op::ps_cmpu1 || i.op == tool::Op::ps_cmpo0 || i.op == tool::Op::ps_cmpo1;
    if (const Floats found = get(g.ctx); !same(expected, found, compares ? 32 : i.rd(), model.match)) report(i, before, expected, found);
}

bool has(const tool::Insn& i, tool::Field field) {
    for (const tool::Field f : tool::info(i.op).operands) if (f == field) return true;
    return false;
}

template <class F> void each(const tool::Insn& i, bool all, F with) {
    const size_t n = kSingles.size(), few = kFew.size();
    const auto other = [](const std::vector<uint64_t>& from, size_t k) { return from[(k * 5 + 3) % from.size()]; };                 // for the second half: never the same
    if (all) {
        if (has(i, tool::Field::frC) && has(i, tool::Field::frB)) {
            for (size_t a = 0; a < few; ++a) for (size_t c = 0; c < few; ++c) for (size_t b = 0; b < few; ++b)
                with(Operands{{kFew[a], other(kFew, a + b)}, {kFew[c], other(kFew, c + a)}, {kFew[b], other(kFew, b + c)}});
        } else {
            for (size_t a = 0; a < n; ++a) for (size_t b = 0; b < n; ++b)
                with(Operands{{kSingles[a], other(kSingles, a + b)}, {kSingles[b], other(kSingles, b)}, {kSingles[b], other(kSingles, b)}});
        }
        for (const uint64_t d : kDoubles) {                             // each operand in turn is no single
            with(Operands{{d, some_single()}, {some_single(), some_single()}, {some_single(), some_single()}});
            with(Operands{{some_single(), some_single()}, {d, some_single()}, {some_single(), some_single()}});
            with(Operands{{some_single(), some_single()}, {some_single(), some_single()}, {d, some_single()}});
        }
    }
    for (int k = 0; k < (all ? 1500 : 150); ++k) with(Operands{{some_single(), some_single()}, {some_single(), some_single()}, {some_single(), some_single()}});
    for (int k = 0; k < (kExact ? 500 : 50); ++k) with(Operands{{some_double(), some_single()}, {some_double(), some_single()}, {some_double(), some_single()}});
}

// Singles whose a * c lies exactly between two singles, with a b that is next to nothing and decides; or between two denormal ones, where the even one wins.
Operands halfway(int half, bool subtract) {
    const auto bits = [](double v) { uint64_t d; std::memcpy(&d, &v, sizeof d); return d; };
    Operands o{{some_single(), some_single()}, {some_single(), some_single()}, {some_single(), some_single()}};
    const uint64_t r = noise();
    const bool low = (r >> 60 & 3) == 0;
    double a, b = 0, c;
    if (low) {                                                          // an odd number of halves of the smallest single
        a = std::ldexp(double(1 + 2 * (r % 1000)), -75);
        c = std::ldexp(double(1 + 2 * (r / 1000 % 1000)), -75);
    } else {
        uint64_t p, q;
        do { p = 4097 + (noise() % 2047) * 2; q = 4097 + (noise() % 2047) * 2; } while (p * q >= 1u << 25);                          // 25 bits, the last of them 1
        a = std::ldexp(double(p), -30 - int(r >> 40 & 15));
        c = double(q);
        b = double(float(a * c * std::ldexp(r >> 62 & 1 ? 1.0 : -1.0, -54 - int(r >> 46 & 31))));
    }
    const double sign = r >> 63 ? -1 : 1;
    o.a[half] = bits(sign * a);
    o.c[half] = bits(c);
    o.b[half] = bits(subtract ? -sign * b : sign * b);
    return o;
}
}  // namespace

void arithmetic_against_the_model() {
    const PairedGuest& g = guest();
    Floats before;
    for (auto& f : before.f) for (uint64_t& half : f) half = noise();
    for (uint32_t state = 0; state < 8; ++state) {
        before.fpscr = 0x90000000u | state;                             // the rounding mode, NI, and something for the record forms to put into CR1
        std::vector<tool::Op> seen;
        for (size_t n = 0; n < g.words.size(); ++n) {
            const tool::Insn i = g.insn(n);
            CHECK(i.op != tool::Op::invalid && g.table.find(i.address) != g.table.miss());
            const bool all = std::find(seen.begin(), seen.end(), i.op) == seen.end();
            if (all) seen.push_back(i.op);
            each(i, all, [&](const Operands& o) { run(i, before, o); });
        }
    }

    using tool::Op;
    uint64_t wrong_twice = 0;
    for (size_t n = 0; n < g.words.size(); ++n) {
        const tool::Insn i = g.insn(n);
        const bool subtract = i.op == Op::ps_msub || i.op == Op::ps_nmsub, sum = subtract || i.op == Op::ps_madd || i.op == Op::ps_nmadd;
        if (!sum || i.record() || i.rd() != 3 || i.ra() == 3) continue;
        for (int k = 0; k < 6000; ++k) {
            rest_mode();
            const int half = k & 1;
            const Operands o = halfway(half, subtract);
            before.fpscr = 0x90000000u | (k % 3 ? 0 : k / 3 % 8);
            run(i, before, o);
            Soft wide, twice, once;                                     // how often two roundings would have shown
            once.single = twice.single = true;
            wrong_twice += twice.round(wide.multiply_add(o.a[half], o.c[half], o.b[half], subtract)) != once.multiply_add(o.a[half], o.c[half], o.b[half], subtract);
        }
    }
    rest_mode();
    std::printf("  %llu runs, %llu halves compared; of the sums %llu would be wrong if rounded twice\n", (unsigned long long)g_runs, (unsigned long long)g_promised, (unsigned long long)wrong_twice);
    CHECK(g_runs > 200000);
    CHECK(g_promised > g_runs * 3 / 2);
    CHECK(wrong_twice > 1000);
}

// The code of each instruction against the model of every other one, which has to notice: operands that do not tell two instructions apart would prove nothing.
void every_instruction_is_told_apart() {
    PairedGuest& g = guest();
    std::vector<tool::Insn> all;                                        // the first of each, whose result lies apart from its operands
    for (size_t n = 0; n < g.words.size(); ++n)
        if (const tool::Insn i = g.insn(n); std::none_of(all.begin(), all.end(), [&](const tool::Insn& o) { return o.op == i.op; })) all.push_back(i);
    CHECK_EQ(all.size(), size_t(29));
    const auto twin = [](tool::Op a, tool::Op b) {                      // these differ in the exceptions they report
        using tool::Op;
        return (a == Op::ps_cmpu0 && b == Op::ps_cmpo0) || (a == Op::ps_cmpu1 && b == Op::ps_cmpo1);
    };
    for (const tool::Insn& code : all)
        for (const tool::Insn& model : all) {
            if (code.op == model.op || twin(code.op, model.op) || twin(model.op, code.op)) continue;
            bool noticed = false;
            for (int k = 0; k < 60 && !noticed; ++k) {
                Floats before;
                for (auto& f : before.f) for (uint64_t& half : f) half = random_single();
                Floats expected = before;
                PairModel m(expected, kExact, kFast);
                m.run(model);
                put(g.ctx, before);
                g.call(code.address);
                noticed = !same(expected, get(g.ctx), model.rd(), m.match);
            }
            CHECK(noticed);
            if (!noticed) std::printf("  the code of %s passes for %s\n", text(code).c_str(), text(model).c_str());
        }
}

}  // namespace nue::legacy::ppc::test
