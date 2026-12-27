// Runs every instruction of list.hpp as recompiled code, over the edges of the numbers and all states of XER that matter, and compares all registers with the model
// of reference.hpp: what the instruction must change, and that it changes nothing else. On the 750 family the upper halves of the registers hold noise and only the
// low words are compared, which is what the recompiler promises there.
#include "guest.h"
#include "integer/list.hpp"
#include "integer/reference.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <algorithm>
#include <type_traits>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr bool kCell = std::is_same_v<PPCContext, PPCContextCell>;
constexpr Cpu kCpu = kCell ? Cpu::Cell : Cpu::Gekko;
constexpr uint64_t kSeen = kCell ? ~uint64_t(0) : 0xFFFFFFFFu;

PPCFunctionTable* g_table;
uint8_t g_no_memory[16];                                                // these instructions touch none

uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

const std::vector<uint64_t>& edges() {
    static const std::vector<uint64_t> values = [] {
        std::vector<uint64_t> v = {0, 1, 2, 5, 31, 32, 33, 63, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, 0xFFFFFFFF, 0x12345678, 0x9ABCDEF0};
        if (kCell)
            for (const uint64_t w : {0x0000000100000000ull, 0x00000001FFFFFFFFull, 0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, 0x8000000000000001ull, 0xFFFFFFFF00000000ull, 0xFFFFFFFF7FFFFFFFull,
                     0xFFFFFFFF80000000ull, 0xFFFFFFFFFFFFFFFEull, 0xFFFFFFFFFFFFFFFFull, 0x123456789ABCDEF0ull, 64ull, 127ull}) v.push_back(w);
        return v;
    }();
    return values;
}

void put(PPCContext& c, const Registers& g) {
    for (int n = 0; n < 32; ++n) c.r[n].u64 = g.r[n];
    PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (int n = 0; n < 8; ++n) cr[n]->set(g.cr >> (28 - 4 * n));
    c.xer.set(g.xer);
    c.lr = g.lr;
    c.ctr.u64 = g.ctr;
}
Registers get(const PPCContext& c) {
    Registers g;
    for (int n = 0; n < 32; ++n) g.r[n] = c.r[n].u64;
    const PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (int n = 0; n < 8; ++n) g.cr |= cr[n]->get() << (28 - 4 * n);
    g.xer = c.xer.get();
    g.lr = c.lr;
    g.ctr = c.ctr.u64;
    return g;
}
bool same(const Registers& a, const Registers& b) {
    for (int n = 0; n < 32; ++n) if ((a.r[n] ^ b.r[n]) & kSeen) return false;
    return a.cr == b.cr && a.xer == b.xer && a.lr == b.lr && a.ctr == b.ctr;
}

void report(const tool::Insn& i, const Registers& before, const Registers& expected, const Registers& found) {
    ++nue_test::failures();
    static int shown;
    if (++shown > 40) return;
    std::printf("  FAIL %s: r0 %llx, r3 %llx, r4 %llx, r5 %llx, cr %08x, xer %08x\n", text(i).c_str(), (unsigned long long)before.r[0], (unsigned long long)before.r[3],
                (unsigned long long)before.r[4], (unsigned long long)before.r[5], before.cr, before.xer);
    for (int n = 0; n < 32; ++n)
        if ((expected.r[n] ^ found.r[n]) & kSeen) std::printf("       r%d is %llx, not %llx\n", n, (unsigned long long)(found.r[n] & kSeen), (unsigned long long)(expected.r[n] & kSeen));
    if (expected.cr != found.cr) std::printf("       cr is %08x, not %08x\n", found.cr, expected.cr);
    if (expected.xer != found.xer) std::printf("       xer is %08x, not %08x\n", found.xer, expected.xer);
    if (expected.lr != found.lr || expected.ctr != found.ctr) std::printf("       lr or ctr has changed\n");
}

uint64_t g_runs;
void run(PPCContext& c, const tool::Insn& i, const Registers& before) {
    Registers expected = before;
    ++nue_test::checks();
    ++g_runs;
    if (!Model(expected, kCell).run(i)) { ++nue_test::failures(); std::printf("  the model does not know %s\n", text(i).c_str()); return; }
    put(c, before);
    ppc_call(c, g_no_memory, i.address);
    if (const Registers found = get(c); !same(expected, found)) report(i, before, expected, found);
}

// Calls `with` for every state an instruction is tried in.
template <class F> void each_state(const tool::Insn& i, F with) {
    const std::vector<uint64_t>& e = edges();
    constexpr uint32_t kStates[4] = {0, kCa, kSo, kSo | kOv | kCa | 0x55};
    Registers before;
    for (uint64_t& r : before.r) r = noise();
    before.lr = noise();
    before.ctr = noise();
    // The three register fields, whatever each of them means: every pair of values meets in (rA, rB) and in (rS, rB), and what is in the result's register varies.
    for (size_t x = 0; x < e.size(); ++x)
        for (size_t y = 0; y < e.size(); ++y)
            for (uint32_t state = 0; state < 2; ++state) {
                const auto edge = [&](size_t k) { return kCell ? e[k % e.size()] : e[k % e.size()] | noise() << 32; };
                before.r[i.bits(6, 11)] = edge(x + y);
                before.r[i.bits(11, 16)] = edge(x);
                before.r[i.bits(16, 21)] = edge(y);
                before.cr = uint32_t(noise() >> 16);
                before.xer = kStates[((x + y) & 1) * 2 + state];
                with(before);
            }
}

TEST_CASE(against_the_model) {
    PPCContext c;
    ppc_clear(c, *g_table);
    const std::vector<uint32_t> words = integer_words(kCpu);
    for (size_t n = 0; n < words.size(); ++n) {
        const tool::Insn i = tool::decode(words[n], integer_function(n), tool::profile(kCpu));
        CHECK(i.op != tool::Op::invalid);
        CHECK(g_table->find(i.address) != g_table->miss());
        each_state(i, [&](const Registers& before) { run(c, i, before); });
    }
    std::printf("  %zu instructions, %llu runs\n", words.size(), (unsigned long long)g_runs);
    CHECK(words.size() > (kCell ? 1900u : 1450u));
    CHECK_EQ(g_runs, uint64_t(words.size()) * edges().size() * edges().size() * 2);
}

// The operands and the comparison are sharp enough to tell an instruction from its neighbour in the list, which is mostly itself with a dot, with another amount or
// another mask, or a relative: the code of one is held against the model of the other, and that has to fail somewhere. A translation that takes one for the other
// would be found in the same way. What stays alike does the same thing: a nop and a hint, a field moved to itself, one word that is in the list twice.
TEST_CASE(neighbours_differ) {
    PPCContext c;
    ppc_clear(c, *g_table);
    const std::vector<uint32_t> words = integer_words(kCpu);
    size_t pairs = 0, told_apart = 0;
    for (size_t n = 0; n + 1 < words.size(); ++n) {
        if (words[n] == words[n + 1]) continue;
        ++pairs;
        const tool::Insn i = tool::decode(words[n], integer_function(n), tool::profile(kCpu)), other = tool::decode(words[n + 1], 0, tool::profile(kCpu));
        bool differs = false;
        each_state(i, [&](const Registers& before) {
            if (differs) return;
            Registers expected = before;
            Model(expected, kCell).run(other);
            put(c, before);
            ppc_call(c, g_no_memory, i.address);
            differs = !same(expected, get(c));
        });
        told_apart += differs;
        if (!differs) std::printf("  alike: %s and %s\n", text(i).c_str(), text(other).c_str());
    }
    std::printf("  %zu of %zu neighbours told apart\n", told_apart, pairs);
    CHECK(told_apart * 100 >= pairs * 98);
}

TEST_CASE(against_known_results) {
    PPCContext c;
    ppc_clear(c, *g_table);
    const std::vector<uint32_t> words = integer_words(kCpu);
    size_t seen = 0;
    for (const Known& k : known_results()) {
        if (k.cell != kCell) continue;
        ++seen;
        const size_t n = size_t(std::find(words.begin(), words.end(), k.word) - words.begin());
        const tool::Insn i = tool::decode(k.word, integer_function(n), tool::profile(kCpu));
        Registers before, expected;
        before.r[3] = 0x1111111111111111ull;
        before.r[4] = k.r4;
        before.r[5] = k.r5;
        before.xer = k.xer;
        expected = before;
        expected.r[3] = k.r3;
        expected.cr = k.cr0 << 28;
        expected.xer = k.xer_after;
        put(c, before);
        ppc_call(c, g_no_memory, i.address);
        ++nue_test::checks();
        if (const Registers found = get(c); !same(expected, found)) report(i, before, expected, found);
    }
    CHECK(seen > 30);
}
}  // namespace

int main(int argc, char** argv) {
    Program program;
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    PPCFunctionTable table(ppc_miss(static_cast<PPCContext*>(nullptr)));
    ppc_add_module(table, guest_module);
    g_table = &table;
    CHECK_EQ(guest_module.code_hash, code_hash(program));
    RUN(against_the_model);
    RUN(against_known_results);
    RUN(neighbours_differ);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
